#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/cdev.h>
#include <linux/fs.h>
#include <linux/uaccess.h>       /* copy_to/from_user */
#include <linux/gpio/consumer.h> /* 第七层新版 GPIO 榨汁机 API */

#define ALARM_CNT   1
#define ALARM_NAME  "alarm"

struct alarm_dev{
    dev_t devid;
    struct cdev cdev;
    struct class *class;
    struct device *device;

    struct gpio_desc *beep;
    struct gpio_desc *led;

};

static struct alarm_dev alarm;

static int alarm_open(struct inode *inode, struct file *filp)
{
    /* 核心基石技巧：把全局结构体指针存到私有数据里，以后随便用 */
    filp->private_data = &alarm;
    return 0;
}

static ssize_t alarm_write(struct file *filp, const char __user *buf, size_t cnt, loff_t *offt)
{
    struct alarm_dev *dev = filp->private_data;
    unsigned char databuf[1];
    int ret;

    /* 绝对防御：必须用 copy_from_user 把数据从用户态搬到内核态 */
    ret = copy_from_user(databuf, buf, 1);
    if (ret < 0) {
        printk("alarm write failed!\n");
        return -EFAULT;
    }

    /* 业务逻辑：收到 1 报警全开，收到 0 报警全关 */
    if (databuf[0] == 1) {
        /* gpiod_set_value 会自动处理 active-low/high 的逻辑反转！*/
        gpiod_set_value(dev->led, 1);
    } else if (databuf[0] == 0) {
        gpiod_set_value(dev->led, 0);
    }

    return 1;
}

static struct file_operations alarm_fops = {
    .owner = THIS_MODULE,
    .open = alarm_open,
    .write = alarm_write,
};

static int alarm_probe(struct platform_device *pdev)
{

    printk("Alarm device found in DT! Start probing...\n");

    // alarm.beep = gpiod_get(&pdev->dev,"beep",GPIOD_OUT_LOW);

    // if (IS_ERR(alarm.beep)) {
    //     printk("Can't get beep gpio\n");
    //     return PTR_ERR(alarm.beep);
    // }

    alarm.led = gpiod_get(&pdev->dev,"led",GPIOD_OUT_LOW);
    if (IS_ERR(alarm.led)) {
        printk("Can't get led gpio\n");
        return PTR_ERR(alarm.led);
    }

    alloc_chrdev_region(&alarm.devid, 0, ALARM_CNT, ALARM_NAME);

    cdev_init(&alarm.cdev,&alarm_fops);
    cdev_add(&alarm.cdev,alarm.devid,ALARM_CNT);

    alarm.class = class_create(THIS_MODULE,ALARM_NAME);
    alarm.device = device_create(alarm.class,NULL,alarm.devid,NULL,ALARM_NAME);

    return 0;
}

static int alarm_remove(struct platform_device *pdev)
{
   // gpiod_put(alarm.beep);
    gpiod_put(alarm.led);

    cdev_del(&alarm.cdev);
    unregister_chrdev_region(alarm.devid, ALARM_CNT);

    device_destroy(alarm.class, alarm.devid);
    class_destroy(alarm.class);

    printk("Alarm device removed!\n");
    return 0;
}

static const struct of_device_id alarm_of_match[] = {
    { .compatible = "my,alarm-device"},
    {       }
};

MODULE_DEVICE_TABLE(of, alarm_of_match);

static struct platform_driver alarm_driver = {
    .driver = {
        .name = "imx6ull-alarm",
        .of_match_table = alarm_of_match, 
    },
    .probe = alarm_probe,
    .remove = alarm_remove,
};

module_platform_driver(alarm_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("book");
MODULE_INFO(intree, "Y");