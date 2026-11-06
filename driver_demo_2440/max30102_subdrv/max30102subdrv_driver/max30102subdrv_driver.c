#include <linux/init.h>
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/i2c.h>
#include <linux/uaccess.h>
#include <linux/miscdevice.h>
#include <linux/delay.h>
#include <linux/interrupt.h>
#include <linux/irqreturn.h>
#include <linux/irqflags.h>
#include <linux/errno.h>

#define MAX30102_SLAVE_ADDRESS      0x57
#define MAX30102_PART_ID            0x15

#define MAX30102_REG_INTR_STATUS_1  0x00
#define MAX30102_REG_INTR_STATUS_2  0x01
#define MAX30102_REG_INTR_ENABLE_1  0x02
#define MAX30102_REG_INTR_ENABLE_2  0x03
#define MAX30102_REG_FIFO_WR_PTR    0x04
#define MAX30102_REG_OVF_COUNTER    0x05
#define MAX30102_REG_FIFO_RD_PTR    0x06
#define MAX30102_REG_FIFO_DATA      0x07
#define MAX30102_REG_FIFO_CONFIG    0x08
#define MAX30102_REG_MODE_CONFIG    0x09
#define MAX30102_REG_SPO2_CONFIG    0x0A
#define MAX30102_REG_LED1_PA        0x0C
#define MAX30102_REG_LED2_PA        0x0D
#define MAX30102_REG_PILOT_PA       0x10
#define MAX30102_REG_REV_ID         0xFE
#define MAX30102_REG_PART_ID        0xFF

#define MAX30102_FIFO_BYTES_PER_SAMPLE 6

static wait_queue_head_t max30102_waitqueue;
static int max30102_data_ready;
static struct i2c_client *max30102_client;

static ssize_t max30102_read(struct file *fp, char __user *puser, size_t n, loff_t *off);
static int max30102_probe(struct i2c_client *client, const struct i2c_device_id *id);
static int max30102_remove(struct i2c_client *client);
static int max30102_open(struct inode *inode, struct file *fp);
static int max30102_close(struct inode *inode, struct file *fp);

static const struct i2c_device_id max30102_id_table[] = {
    { "max30102", 0 },
    { }
};
MODULE_DEVICE_TABLE(i2c, max30102_id_table);

static struct file_operations max30102_fops = {
    .owner = THIS_MODULE,
    .read = max30102_read,
    .open = max30102_open,
    .release = max30102_close,
};

static struct i2c_driver max30102_driver = {
    .driver = {
        .name = "max30102_my",
    },
    .probe = max30102_probe,
    .remove = max30102_remove,
    .id_table = max30102_id_table,
};

static struct miscdevice max30102_misc = {
    .minor = MISC_DYNAMIC_MINOR,
    .name = "max30102",
    .fops = &max30102_fops,
};

static int max30102_write_register(unsigned char regaddr, unsigned char data)
{
    unsigned char i2cbuf[2] = { regaddr, data };
    struct i2c_msg msg = {
        .addr = MAX30102_SLAVE_ADDRESS,
        .flags = 0,
        .len = sizeof(i2cbuf),
        .buf = i2cbuf,
    };
    int ret;

    ret = i2c_transfer(max30102_client->adapter, &msg, 1);
    return (ret == 1) ? 0 : ((ret < 0) ? ret : -EIO);
}

static int max30102_read_register(unsigned char regaddr, unsigned char *pdata, int count)
{
    struct i2c_msg msg[2] = {
        {
            .addr = MAX30102_SLAVE_ADDRESS,
            .flags = 0,
            .len = 1,
            .buf = &regaddr,
        },
        {
            .addr = MAX30102_SLAVE_ADDRESS,
            .flags = I2C_M_RD,
            .len = count,
            .buf = pdata,
        }
    };
    int ret;

    ret = i2c_transfer(max30102_client->adapter, msg, 2);
    return (ret == 2) ? 0 : ((ret < 0) ? ret : -EIO);
}

static irqreturn_t max30102_irq_handler(int irqno, void *arg)
{
    max30102_data_ready = 1;
    wake_up_interruptible(&max30102_waitqueue);
    return IRQ_HANDLED;
}

static int max30102_init_chip(void)
{
    int ret;
    unsigned char id = 0;
    unsigned char rev = 0;

    ret = max30102_read_register(MAX30102_REG_PART_ID, &id, 1);
    if (ret)
        return ret;

    ret = max30102_read_register(MAX30102_REG_REV_ID, &rev, 1);
    if (ret)
        return ret;

    printk(KERN_INFO "max30102: part id=%#x revision=%#x\n", id, rev);
    if (id != MAX30102_PART_ID)
        printk(KERN_WARNING "max30102: unexpected part id %#x, expected %#x\n", id, MAX30102_PART_ID);

    ret = max30102_write_register(MAX30102_REG_MODE_CONFIG, 0x40);
    if (ret)
        return ret;
    mdelay(10);

    /* DATARDY interrupt only; clear latched interrupt status before enabling IRQ. */
    ret = max30102_read_register(MAX30102_REG_INTR_STATUS_1, &id, 1);
    if (ret)
        return ret;
    ret = max30102_read_register(MAX30102_REG_INTR_STATUS_2, &id, 1);
    if (ret)
        return ret;

    ret = max30102_write_register(MAX30102_REG_INTR_ENABLE_1, 0x40);
    if (ret)
        return ret;
    ret = max30102_write_register(MAX30102_REG_INTR_ENABLE_2, 0x00);
    if (ret)
        return ret;

    ret = max30102_write_register(MAX30102_REG_FIFO_WR_PTR, 0x00);
    if (ret)
        return ret;
    ret = max30102_write_register(MAX30102_REG_OVF_COUNTER, 0x00);
    if (ret)
        return ret;
    ret = max30102_write_register(MAX30102_REG_FIFO_RD_PTR, 0x00);
    if (ret)
        return ret;

    /* sample average=4, FIFO rollover enabled, almost-full threshold=17. */
    ret = max30102_write_register(MAX30102_REG_FIFO_CONFIG, 0x5F);
    if (ret)
        return ret;

    /* SpO2 mode: Red + IR. */
    ret = max30102_write_register(MAX30102_REG_MODE_CONFIG, 0x03);
    if (ret)
        return ret;

    /* ADC range=4096nA, sample rate=100Hz, pulse width=411us/18-bit. */
    ret = max30102_write_register(MAX30102_REG_SPO2_CONFIG, 0x27);
    if (ret)
        return ret;

    ret = max30102_write_register(MAX30102_REG_LED1_PA, 0x24);
    if (ret)
        return ret;
    ret = max30102_write_register(MAX30102_REG_LED2_PA, 0x24);
    if (ret)
        return ret;

    return max30102_write_register(MAX30102_REG_PILOT_PA, 0x7F);
}

static int max30102_open(struct inode *inode, struct file *fp)
{
    int ret;

    ret = max30102_init_chip();
    if (ret)
        return ret;

    max30102_data_ready = 0;
    init_waitqueue_head(&max30102_waitqueue);

    ret = request_irq(IRQ_EINT0, max30102_irq_handler,
                      IRQF_TRIGGER_FALLING | IRQF_DISABLED,
                      "max30102_irq", NULL);
    if (ret)
        return ret;

    return 0;
}

static int max30102_close(struct inode *inode, struct file *fp)
{
    disable_irq(IRQ_EINT0);
    free_irq(IRQ_EINT0, NULL);
    return 0;
}

static int max30102_fifo_readbytes(unsigned char *pdata)
{
    int ret;
    unsigned char status;

    ret = max30102_read_register(MAX30102_REG_INTR_STATUS_1, &status, 1);
    if (ret)
        return ret;
    ret = max30102_read_register(MAX30102_REG_INTR_STATUS_2, &status, 1);
    if (ret)
        return ret;

    return max30102_read_register(MAX30102_REG_FIFO_DATA, pdata,
                                  MAX30102_FIFO_BYTES_PER_SAMPLE);
}

static ssize_t max30102_read(struct file *fp, char __user *puser, size_t n, loff_t *off)
{
    unsigned char i2cbuf[MAX30102_FIFO_BYTES_PER_SAMPLE] = {0};
    int ret;

    if (n < MAX30102_FIFO_BYTES_PER_SAMPLE)
        return -EINVAL;

    ret = wait_event_interruptible(max30102_waitqueue, max30102_data_ready);
    if (ret)
        return ret;

    max30102_data_ready = 0;

    ret = max30102_fifo_readbytes(i2cbuf);
    if (ret)
        return ret;

    if (copy_to_user(puser, i2cbuf, MAX30102_FIFO_BYTES_PER_SAMPLE))
        return -EFAULT;

    return MAX30102_FIFO_BYTES_PER_SAMPLE;
}

static int max30102_probe(struct i2c_client *client, const struct i2c_device_id *id)
{
    int ret;

    max30102_client = client;

    ret = misc_register(&max30102_misc);
    if (ret)
        return ret;

    printk(KERN_INFO "max30102: probe ok name=%s addr=%#x\n", client->name, client->addr);
    return 0;
}

static int max30102_remove(struct i2c_client *client)
{
    misc_deregister(&max30102_misc);
    max30102_client = NULL;
    return 0;
}

static int __init max30102subdrv_driver_init(void)
{
    int ret;

    ret = i2c_add_driver(&max30102_driver);
    if (ret)
        return ret;

    printk(KERN_INFO "max30102 subdrv driver init\n");
    return 0;
}

static void __exit max30102subdrv_driver_exit(void)
{
    i2c_del_driver(&max30102_driver);
    printk(KERN_INFO "max30102 subdrv driver exit\n");
}

module_init(max30102subdrv_driver_init);
module_exit(max30102subdrv_driver_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("pute, modified for MAX30102");
MODULE_VERSION("V1.0-max30102");
