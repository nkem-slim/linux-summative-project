#include <bits/pthreadtypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <time.h>

#define QUEUE_CAPACITY 5
#define TOTAL_RESERVATIONS 15
#define PRODUCE_DELAY 1
#define CONSUME_DELAY 3
#define MONITOR_INTERVAL 4

typedef struct {
    int reservation_id;
    int book_id;
} Reservation;

// shared reservation queue (circular buffer)
Reservation queue[QUEUE_CAPACITY];
int queue_front = 0;
int queue_rear = 0;
int queue_count = 0;

// shared statistics
int total_submitted = 0;
int total_processed = 0;
int total_approved = 0;
int total_rejected = 0;

// set by the consumer once all reservations have been processed, - and tells the monitoring thread when it is safe to stop
int all_done = 0;

// one mutext protects the queue and the statistics below, since every thread that touches one of them also touches the other
pthread_mutex_t shared_mutex = PTHREAD_MUTEX_INITIALIZER;

// signalled by the producer whenever a request is added to the queue
pthread_cond_t queue_not_empty = PTHREAD_COND_INITIALIZER;

// signalled by the consumer whenever a request is removed from the queue
pthread_cond_t queue_not_full = PTHREAD_COND_INITIALIZER;

// functions definitions
void* produce_reservations(void* arg);
void* consume_reservations(void* arg);
void* monitor_reservations(void* arg);

// produce thread: generates reservation requests and places them in the queue
void* produce_reservation(void* arg)
{
    int i;
    for(i = 1;i<= TOTAL_RESERVATIONS; i++)
    {
        // simulate the tiem it takes a student to submit a reservation
        sleep(PRODUCE_DELAY);

        Reservation request;
        request.reservation_id = i;
        request.book_id = (rand() % 50) + 1;

        // lock before touching the shared queue
        pthread_mutex_lock(&shared_mutex);

        // wait here while the queue is full, releasing the mutex until signalled
        while(queue_count == QUEUE_CAPACITY)
        {
            printf("Producer: queue full, reservation %d is waiting for space\n", request.reservation_id);
            pthread_cond_wait(&queue_not_full, &shared_mutex);
        }

        // insert into the circular buffer
        queue[queue_rear] = request;
        queue_rear = (queue_rear + 1) % QUEUE_CAPACITY;
        queue_count++;
        total_submitted++;

        printf("Producer: submitted reservation %d for book %d (queue size: %d)\n", request.reservation_id, request.book_id, queue_count);

        // wake up a consumer that may be waiting on an empty queue
        pthread_cond_signal(&queue_not_empty);

        pthread_mutex_unlock(&shared_mutex);
    }

    return NULL;
}
