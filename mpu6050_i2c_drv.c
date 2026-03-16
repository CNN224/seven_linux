#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/regmap.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/uaccess.h>

#define MPU6050_PWR_MGMT_1      0x6B
#define MPU6050_SMPLRT_DIV      0x19
#define MPU6050_CONFIG          0x1A
#define MPU6050_GYRO_CONFIG     0x1B
#define MPU6050_ACCEL_CONFIG    0x1C
#define MPU6050_ACCEL_XOUT_H    0x3B  /* 14字节数据连续读取的起始地址 */

struct mpu6050_dev {
    struct regmap *regmap;
    struct miscdevice miscdev;
};

static ssize_t mpu6050_read(struct file *filp, char __user *buf, size_t cnt, loff_t *offt)
{
    struct mpu6050_dev *dev = container_of(filp->private_data, struct mpu6050_dev, miscdev);
    u8 data[14];
    int ret;

    if (cnt != 14) {
        return -EINVAL;
    }

    ret = regmap_bulk_read(dev->regmap,MPU6050_ACCEL_XOUT_H,data,14);
    if (ret) {
        printk(KERN_ERR "MPU6050 read regmap failed!\n");
        return ret;
    }

    ret = copy_to_user(buf,data,14);
    if(ret){
        return -EFAULT;
    }

    return 14;
}

static int mpu6050_open(struct inode *inode, struct file *filp)
{
    return 0;
}

static const struct file_operations mpu6050_fops = {
    .owner = THIS_MODULE,
    .open  = mpu6050_open,
    .read  = mpu6050_read,
};

static const struct regmap_config mpu6050_regmap_config = {
    .reg_bits = 8,
    .val_bits = 8,
};

static void mpu6050_hw_init(struct regmap *regmap)
{
    /* 解除睡眠模式，开启内部时钟 */
    regmap_write(regmap, MPU6050_PWR_MGMT_1, 0x00);
    /* 采样率 50Hz */
    regmap_write(regmap, MPU6050_SMPLRT_DIV, 0x13);
    /* 低通滤波 */
    regmap_write(regmap, MPU6050_CONFIG, 0x04);
    /* 陀螺仪满量程 +-2000度/秒 */
    regmap_write(regmap, MPU6050_GYRO_CONFIG, 0x18);
    /* 加速度计满量程 +-2g */
    regmap_write(regmap, MPU6050_ACCEL_CONFIG, 0x00);
}

static int mpu6050_probe(struct i2c_client *client, const struct i2c_device_id *id)
{
    struct mpu6050_dev *mydev;
    int ret;

    printk(KERN_INFO "MPU6050 I2C Driver Probing...\n");

    mydev = devm_kzalloc(&client->dev, sizeof(*mydev), GFP_KERNEL);
    if (!mydev) return -ENOMEM;

    mydev->regmap = devm_regmap_init_i2c(client, &mpu6050_regmap_config);
    if (IS_ERR(mydev->regmap)) {
        printk(KERN_ERR "Failed to init regmap\n");
        return PTR_ERR(mydev->regmap);
    }

    mpu6050_hw_init(mydev->regmap);

    mydev->miscdev.minor = MISC_DYNAMIC_MINOR; /* 系统动态分配次设备号 */
    mydev->miscdev.name = "mpu6050";           /* 决定了节点名字是 /dev/mpu6050 */
    mydev->miscdev.fops = &mpu6050_fops;

    ret = misc_register(&mydev->miscdev);
    if (ret) {
        printk(KERN_ERR "Failed to register misc device\n");
        return ret;
    }

    i2c_set_clientdata(client, mydev);

    printk(KERN_INFO "MPU6050 Probe Success!\n");
    return 0;
}

static int mpu6050_remove(struct i2c_client *client)
{
    struct mpu6050_dev *mydev = i2c_get_clientdata(client);

    /* 杂项设备的卸载。Regmap 和内存由 devm_ 自动释放！ */
    misc_deregister(&mydev->miscdev);
    
    printk(KERN_INFO "MPU6050 Removed!\n");
    return 0;
}

/* 匹配列表：必须和设备树里 &i2c1 下的 compatible 绝对一致！ */
static const struct of_device_id mpu6050_of_match[] = {
    { .compatible = "invensense,mpu6050" },
    { /* Sentinel */ }
};

static const struct i2c_device_id mpu6050_id[] = {
    { "mpu6050", 0 },
    { }
};

MODULE_DEVICE_TABLE(of, mpu6050_of_match);

static struct i2c_driver mpu6050_driver = {
    .driver = {
        .name = "mpu6050-i2c",
        .of_match_table = mpu6050_of_match,
    },
    .probe = mpu6050_probe,
    .remove = mpu6050_remove,
    .id_table = mpu6050_id,
};

/* 替代掉冗余的 init/exit，一键注册 I2C 驱动 */
module_i2c_driver(mpu6050_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("book");
MODULE_INFO(intree, "Y");