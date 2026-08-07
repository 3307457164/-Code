#ifndef __QUEUE_H__
#define __QUEUE_H__

#include "Type_def.h"

typedef struct 
{
    u8 *buf;      /* 缓冲区指针（外部提供） */
    u8  size;     /* 缓冲区大小（字节数） */
    u8  write;    /* 写位置 */
    u8  read;     /* 读位置 */
}Queue_t;

void Queue_Init(Queue_t* q,u8* buf ,u8 size);
u8 EnQueue(Queue_t* q,u8 dat);
u8 Dequeue(Queue_t* q,u8* dat);

#endif