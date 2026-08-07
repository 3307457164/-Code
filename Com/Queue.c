#include "Queue.h"

/**
 * @brief 队列初始化
 * @param q 队列句柄(一个结构体指针)
 * @param buf 队列数组缓冲区
 * @param size 队列深度
 */
void Queue_Init(Queue_t* q,u8* buf ,u8 size)
{
    q->buf   = buf;
    q->size  = size;
    q->write = 0;
    q->read  = 0;
}

/**
 * @brief 入队
 * @param q 队列句柄
 * @param dat 入队数据
 * @return 0:队列满入队失败
 */
u8 EnQueue(Queue_t* q,u8 dat)
{
    u8 next;
    next = (u8)((q->write+1)%q->size);
    if (next == q->read)return 0;
    q->buf[q->write] = dat;
    q->write = next;
    return 1;
}

/**
 * @brief 出队
 * @param q 队列句柄
 * @param dat 出队数据存储的地方
 * @return 0:空队列 1:读取成功
 */
u8 Dequeue(Queue_t* q,u8* dat)
{
    if (q->read == q->write)  /* 空 */
    return 0;
    *dat = q->buf[q->read];
    q->read = (u8)((q->read + 1) % q->size);
    return 1;
}
