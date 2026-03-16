#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <pthread.h>
#include <math.h>
#include <linux/input.h>

#define MPU_DEV   "/dev/mpu6050"
#define ALARM_DEV "/dev/alarm"

#define TILT_THRESHOLD 45.0

volatile int alarm_active = 0;
int alarm_fd = -1;

void *sensor_thread_func(void *arg){
    int mpu_fd;
    unsigned char data[14];
    short ax, ay, az;
    double pitch, roll;
    unsigned char alarm_cmd;

    mpu_fd = open(MPU_DEV, O_RDONLY);
    if (mpu_fd < 0) {
        perror("打不开 MPU6050 节点");
        pthread_exit(NULL);
    }

    printf("[Sensor] 姿态监控线程已启动...\n");

    while (1) {
        /* 读取 14 字节原始数据 */
       
        if (read(mpu_fd, data, 14) == 14) {
            /* MPU6050 是大端模式 (高位在前)，需要组合拼成 16 位有符号数 */
            ax = (data[0] << 8) | data[1];
            ay = (data[2] << 8) | data[3];
            az = (data[4] << 8) | data[5];

            /* 使用简单的反三角函数解算静态倾斜角 (基础版)
             * 后期可以在这里替换为极其丝滑的 卡尔曼滤波 (Kalman Filter) 算法
             */
            pitch = atan2(ay, sqrt(ax * ax + az * az)) * 180.0 / M_PI;
            roll  = atan2(ax, sqrt(ay * ay + az * az)) * 180.0 / M_PI;

             printf("Pitch: %.2f, Roll: %.2f\n", pitch, roll); // 调试时可以打开

            /* 核心决策逻辑：一旦倾斜角超过阈值，且警报没响，立刻触发！ */
            if ((fabs(pitch) > TILT_THRESHOLD || fabs(roll) > TILT_THRESHOLD) && alarm_active == 0) {
                printf("\n[!!! sos !!!] down/down\n");
                alarm_active = 1;
                
                /* 往 /dev/alarm 写入 1，让底层的 led 和 beep 工作 */
                alarm_cmd = 1;
                write(alarm_fd, &alarm_cmd, 1);
            }
        }
        /* 延时 50ms (相当于 20Hz 的采样率，防止跑满 CPU) */
        usleep(50000); 
    }
    close(mpu_fd);
    return NULL;
}

void *key_thread_func(void *arg) {
    int key_fd;
    struct input_event ev;
    unsigned char alarm_cmd_key;
    char *input_dev_path = (char *)arg;

    key_fd = open(input_dev_path, O_RDONLY);
    if (key_fd < 0) {
        printf("no_open_key: %s\n", input_dev_path);
        pthread_exit(NULL);
    }

    printf("[Key] key_start (%s)...\n", input_dev_path);

    /* 阻塞式读取 Input 事件 (没有按键按下时，线程会在这里死等，完全不占 CPU) */
    while (read(key_fd, &ev, sizeof(struct input_event)) > 0) {
        
        if (ev.type == EV_KEY && ev.code == KEY_0 && ev.value == 1) {
            if (alarm_active == 1) {
                printf("[Key] key_no_led\n");
                alarm_active = 0;
                
                /* 往 /dev/alarm 写入 0，关闭蜂鸣器和 LED */
                alarm_cmd_key = 0;
                write(alarm_fd, &alarm_cmd_key, 1);
            } else {
                printf("[Key] key_error\n");
            }
        }
    }
    close(key_fd);
    return NULL;
}

int main(int argc, char *argv[]) {
    pthread_t sensor_tid, key_tid;

    /* 检查运行参数，需要传入按键的 event 节点 */
    if (argc != 2) {
        printf("用法: ./app /dev/input/eventX  (X对应你的按键节点)\n");
        return -1;
    }

    printf("=== 防跌倒报警系统初始化 ===\n");

    /* 打开报警器设备 */
    alarm_fd = open(ALARM_DEV, O_WRONLY);
    if (alarm_fd < 0) {
        perror("打不开报警器节点 /dev/alarm");
        return -1;
    }

    /* 确保启动时报警器是关闭状态 */
    unsigned char init_cmd = 0;
    write(alarm_fd, &init_cmd, 1);

    /* 创建两个核心并发线程 */
    pthread_create(&sensor_tid, NULL, sensor_thread_func, NULL);
    pthread_create(&key_tid, NULL, key_thread_func, argv[1]);

    /* 主线程挂起等待 (实际上是个死循环，守护进程) */
    pthread_join(sensor_tid, NULL);
    pthread_join(key_tid, NULL);

    close(alarm_fd);
    return 0;
}