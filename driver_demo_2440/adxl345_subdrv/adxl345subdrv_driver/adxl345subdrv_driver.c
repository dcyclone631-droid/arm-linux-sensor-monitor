#include <linux/init.h>
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/i2c.h>
#include <linux/cdev.h>
#include <linux/uaccess.h>
#include <linux/miscdevice.h>
#include <linux/delay.h>

static struct i2c_client *adxl345_client = NULL;

static struct i2c_device_id adxl345_id_table[] = {
    {"adxl345"},
};

static ssize_t adxl345_read(struct file *fp, char __user *puser, size_t n, loff_t *off);
static int adxl345_probe(struct i2c_client *client, const struct i2c_device_id *id);
static int adxl345_remove(struct i2c_client *client);
static int adxl345_open(struct inode *inode, struct file *fp);

static struct file_operations fops = {
    .owner = THIS_MODULE,
    .read = adxl345_read,
    .open = adxl345_open,
};

struct i2c_driver adxl345_driver = {
    .driver.name = "adxl345_my",
    .probe = adxl345_probe,
    .remove = adxl345_remove,
    .id_table = adxl345_id_table,
};

static struct miscdevice misc = {
    .minor = MISC_DYNAMIC_MINOR,
    .name = "adxl345",
    .fops = &fops,
};

static int adxl345_open(struct inode *inode, struct file *fp)
{
    struct i2c_adapter *adxl345_adp = NULL;
    struct i2c_msg msg;
    unsigned char i2cbuf[2] = {0};
    
    adxl345_adp = adxl345_client->adapter;

    i2cbuf[0] = 0x31;
    i2cbuf[1] = 0x0B;
    msg.addr = 0x53;
    msg.len = 2;
    msg.flags = 0;
    msg.buf = i2cbuf;
    adxl345_adp->algo->master_xfer(adxl345_adp, &msg, 1);

    i2cbuf[0] = 0x2C;
    i2cbuf[1] = 0x08;
    msg.addr = 0x53;
    msg.len = 2;
    msg.flags = 0;
    msg.buf = i2cbuf;
    adxl345_adp->algo->master_xfer(adxl345_adp, &msg, 1);

    i2cbuf[0] = 0x2D;
    i2cbuf[1] = 0x08;
    msg.addr = 0x53;
    msg.len = 2;
    msg.flags = 0;
    msg.buf = i2cbuf;
    adxl345_adp->algo->master_xfer(adxl345_adp, &msg, 1);

    i2cbuf[0] = 0x2E;
    i2cbuf[1] = 0x08;
    msg.addr = 0x53;
    msg.len = 2;
    msg.flags = 0;
    msg.buf = i2cbuf;
    adxl345_adp->algo->master_xfer(adxl345_adp, &msg, 1);

    /* x轴加速度误差调节 */
    i2cbuf[0] = 0x1E;
    i2cbuf[1] = 0x00;
    msg.addr = 0x53;
    msg.len = 2;
    msg.flags = 0;
    msg.buf = i2cbuf;
    adxl345_adp->algo->master_xfer(adxl345_adp, &msg, 1);

    /* y轴加速度误差调节 */
    i2cbuf[0] = 0x1F;
    i2cbuf[1] = 3;
    msg.addr = 0x53;
    msg.len = 2;
    msg.flags = 0;
    msg.buf = i2cbuf;
    adxl345_adp->algo->master_xfer(adxl345_adp, &msg, 1);

    /* z轴加速度误差调节 */
    i2cbuf[0] = 0x20;
    i2cbuf[1] = -2;
    msg.addr = 0x53;
    msg.len = 2;
    msg.flags = 0;
    msg.buf = i2cbuf;
    adxl345_adp->algo->master_xfer(adxl345_adp, &msg, 1);

    return 0;
}

static ssize_t adxl345_read(struct file *fp, char __user *puser, size_t n, loff_t *off)
{
    struct i2c_adapter *adxl345_adp = NULL;
    struct i2c_msg msg;
    unsigned char i2cbuf[6] = {0};

    adxl345_adp = adxl345_client->adapter;

    i2cbuf[0] = 0x32;
    msg.addr = 0x53;
    msg.len = 1;
    msg.flags = 0;
    msg.buf = i2cbuf;
    adxl345_adp->algo->master_xfer(adxl345_adp, &msg, 1);

    msg.addr = 0x53;
    msg.len = 6;
    msg.flags = I2C_M_RD;
    msg.buf = i2cbuf;
    adxl345_adp->algo->master_xfer(adxl345_adp, &msg, 1);

    copy_to_user(puser, i2cbuf, 6);

    return 6;
}

static int adxl345_probe(struct i2c_client *client, const struct i2c_device_id *id)
{
    int ret = 0;

    ret = misc_register(&misc);
    if (ret != 0)
        return ret;

    adxl345_client = client;

    printk("adxl345 probe ok %s %#x!\n", client->name, client->addr);

    return 0;
}

static int adxl345_remove(struct i2c_client *client)
{
    int ret = 0;

    ret = misc_deregister(&misc);
    if (ret != 0)
        return ret;

    return 0;
}

static int __init adxl345subdrv_driver_init(void)
{
    int ret = 0;

    ret = i2c_add_driver(&adxl345_driver);
    if (ret != 0)
        return ret;

    printk("adxl345 subdrv driver init\n");

    return 0;
}

static void __exit adxl345subdrv_driver_exit(void)
{
    i2c_del_driver(&adxl345_driver);

    printk("adxl345 subdrv driver exit\n");

    return;
}

module_init(adxl345subdrv_driver_init);
module_exit(adxl345subdrv_driver_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("pute");
MODULE_VERSION("V1.0");