#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/gpio/consumer.h> /* 第七层：新版 GPIO API */
#include <linux/interrupt.h>     /* 第五层：中断 API */
#include <linux/input.h>         /* 第三层：Input 子系统 API */
#include <linux/delay.h>         /* 延时函数，用于防抖 */

struct key_dev {
    struct gpio_desc *key_gpio;  
    int irq;                     
    struct input_dev *idev;      
};

static irqreturn_t key_top_half(int irq, void *dev_id)
{
    return IRQ_WAKE_THREAD;
}

static irqreturn_t key_bottom_half(int irq, void *dev_id)
{
    struct key_dev *dev = (struct key_dev *)dev_id;
    int val;

    msleep(15);

    val = gpiod_get_value(dev->key_gpio);

    input_report_key(dev->idev, KEY_0, val);

    input_sync(dev->idev);

    return IRQ_HANDLED;
}

static int key_probe(struct platform_device *pdev)
{
    struct device *dev =&pdev->dev;
    struct key_dev *mykey;
    int ret;

    printk(KERN_INFO "Key device found! Probing...\n");

    mykey = devm_kzalloc(dev, sizeof(*mykey), GFP_KERNEL);
    if (!mykey) return -ENOMEM;

    mykey->key_gpio = devm_gpiod_get(dev, "key", GPIOD_IN);
    if (IS_ERR(mykey->key_gpio)) {
        printk(KERN_ERR "Failed to get key gpio\n");
        return PTR_ERR(mykey->key_gpio);
    }

    mykey->irq = gpiod_to_irq(mykey->key_gpio);
    if (mykey->irq < 0) {
        printk(KERN_ERR "Failed to get irq number\n");
        return mykey->irq;
    }

    mykey->idev = devm_input_allocate_device(dev);
    if (!mykey->idev) return -ENOMEM;

    mykey->idev->name = "imx6ull-alarm-key";

    __set_bit(EV_KEY, mykey->idev->evbit);

    __set_bit(KEY_0, mykey->idev->keybit);

    ret = input_register_device(mykey->idev);
    if (ret) {
        printk(KERN_ERR "Failed to register input device\n");
        return ret;
    }

    ret = devm_request_threaded_irq(dev, 
                                    mykey->irq, 
                                    key_top_half, 
                                    key_bottom_half, 
                                    IRQF_TRIGGER_FALLING | IRQF_TRIGGER_RISING, 
                                    "alarm-key-irq", 
                                    mykey); /* 把自定义结构体传给中断函数 */

    if (ret) {
        printk(KERN_ERR "Failed to request threaded irq\n");
        return ret;
    }

    platform_set_drvdata(pdev, mykey);

    return 0;
}

static int key_remove(struct platform_device *pdev)
{
    printk(KERN_INFO "Key device removed! Memory auto-freed.\n");
    return 0;
}

static const struct of_device_id key_of_match[] = {
    { .compatible = "atkalpha-key" },
    { /* Sentinel */ }
};

MODULE_DEVICE_TABLE(of, key_of_match);

static struct platform_driver key_driver = {
    .driver = {
        .name = "imx6ull-key",
        .of_match_table = key_of_match, 
    },
    .probe = key_probe,
    .remove = key_remove,
};

module_platform_driver(key_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("book");
MODULE_INFO(intree, "Y");

