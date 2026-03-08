/* * Ring buffer for BL30 log share to kernel
 * Copyright (C) 2021-2022 amlogic
 *
 */
#include "FreeRTOS.h"
#include "task.h"
#include "ring_buffer.h"
#define LOCK 1

static int amp_lock_init(amp_lock *lock);
static struct ring_buffer_operator ring_buf_opr;
int amp_lock_obtain(amp_lock *lock, int self);
int amp_lock_release(amp_lock *lock, int self);

static void Lock_EnterCritical(void)
{
        taskENTER_CRITICAL();
}

static void Lock_ExitCritical(void)
{
        taskEXIT_CRITICAL();
}

static int amp_lock_init(amp_lock *lock)
{
	//memset(lock,0,sizeof(amp_lock));
	lock->turn = 0;
	lock->req[0] = lock->req[1] = 0;
	return 0;
}

int amp_lock_obtain(amp_lock *lock, int self)
{
#if LOCK
	int other = 1 - self;

    // disable interrupt here
	Lock_EnterCritical();

	lock->req[self] = 1;
	if (lock->req[other])
	{
		lock->req[self] = 0;
		while (lock->turn != self);
		lock->req[self] = 1;
		while (lock->req[other]);
	}
#endif
	return 0;
}
int amp_lock_release(amp_lock *lock, int self)
{
#if LOCK
	int other = 1 - self;
	lock->turn = other;
	lock->req[self] = 0;

    // enable interrupt here
	Lock_ExitCritical();
#endif
	return 0;
}

int lock(void)
{
	return 0;
}

int unlock(void)
{
	return 0;
}

static void init_ring_buffer_operator(struct ring_buffer_operator *rbo,
		unsigned int size)
{
	rbo->magic = MAGIC;
	rbo->size = size - sizeof (struct ring_buffer) + 4;
	rbo->head = 0;
	rbo->tail = 0;
	rbo->len  = 0;
}

static int update_ring_buffer(struct ring_buffer *rb,
		struct ring_buffer_operator *rbo)
{
	if (!rb || !rbo)
		return 1;
	if (rbo->head >= rbo->size)
		return 1;
	if (rbo->len > rbo->size)
		return 1;

	rb->head = rbo->head;
	rb->len = rbo->len;

	return 0;
}

static int get_ring_buffer_operator(struct ring_buffer_operator *rbo,
		struct ring_buffer *rb)
{
	unsigned int head;
	unsigned int len;

	if (!rbo || !rb)
		return 1;
	if (rbo->magic != MAGIC || rb->magic != MAGIC)
		return 1;
	if (rb->size != rbo->size)
		return 1;

	/* This step prevent potential time-of-check/time-of-use issue */
	head = rb->head;
	len = rb->len;

	/* Do local variable validation */
	if (head >= rbo->size)
		return 1;
	if (len > rbo->size)
		return 1;

	rbo->head = head;
	rbo->len = len;

	return 0;
}

struct ring_buffer * init_ring_buffer(unsigned char * buffer,
		unsigned int size)
{
	struct ring_buffer *rb = (struct ring_buffer *)buffer;
	struct ring_buffer_operator *rbo = &ring_buf_opr;

	if (!rb || size < sizeof (struct ring_buffer))
		return NULL;
	if (rb->magic == MAGIC)
		return rb;

	rb->magic = MAGIC;
	rb->size = size - sizeof (struct ring_buffer) + 4;
	rb->head = 0;
	rb->len  = 0;
	amp_lock_init(&rb->lock);
	init_ring_buffer_operator(rbo, size);
	return rb;
}

unsigned int read_ring_buffer(struct ring_buffer *rb,
		unsigned char *buffer, unsigned int size)
{
	unsigned int count;
	unsigned int rlen;
	int ret;
	struct ring_buffer_operator *rbo = &ring_buf_opr;

	amp_lock_obtain(&rb->lock, ARM_CPU);
	ret = get_ring_buffer_operator(rbo, rb);
	if (ret) {
		amp_lock_release(&rb->lock, ARM_CPU);
		return 0;
	}

	//lock();
	count = 0;
	rlen = size < rbo->len ? size : rbo->len;
	while (rlen--) {
		buffer[count++] = rb->data[rbo->head++];
		rbo->head %= rbo->size;
		rbo->len--;
	}
	ret = update_ring_buffer(rb, rbo);
	//unlock();
	amp_lock_release(&rb->lock, ARM_CPU);
	if (ret)
		return 0;

	return count;
}

unsigned int write_ring_buffer(struct ring_buffer *rb,
		unsigned char *buffer, unsigned int size)
{
	unsigned int count;
	unsigned int wlen;
	int ret;
	struct ring_buffer_operator *rbo = &ring_buf_opr;

	amp_lock_obtain(&rb->lock, RISC_V_CPU);
	ret = get_ring_buffer_operator(rbo, rb);
	if (ret) {
		amp_lock_release(&rb->lock, RISC_V_CPU);
		return 0;
	}

	//lock();
	count = 0;
	wlen = size;
	while (wlen--) {
		rb->data[rbo->tail++] = buffer[count++];
		rbo->tail %= rbo->size;
		rbo->len++;
	}

	/* New data will overwrite the old data */
	if (rbo->len > rbo->size) {
		rbo->head = rbo->tail;
		rbo->len = rbo->size;
	}
	ret = update_ring_buffer(rb, rbo);
	//unlock();
	amp_lock_release(&rb->lock, RISC_V_CPU);
	if (ret)
		return 0;

	return count;
}

int reset_ring_buffer(struct ring_buffer *rb)
{
	struct ring_buffer_operator *rbo = &ring_buf_opr;

	if (!rb || rb->magic != MAGIC || rbo->magic != MAGIC)
		return 1;

	rb->head = 0;
	rbo->head = 0;
	rb->len = 0;
	rbo->len = 0;
	rbo->tail = 0;
	amp_lock_init(&rb->lock);

	return 0;
}
