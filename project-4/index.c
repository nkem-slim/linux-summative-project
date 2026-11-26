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

// consumer thread: removes requests from the queue and approved/rejects them
void* consume_reservations(void* arg)
{
    int i;
    for(i = 1;i<= TOTAL_RESERVATIONS; i++)
    {
        pthread_mutex_lock(&shared_mutex);

        // wait here while the queue is empty, releasing the mutex until signalled
        while(queue_count == 0)
        {
            printf("Staff: queue empty, waiting for a reservation request\n");
            pthread_cond_wait(&queue_not_empty, &shared_mutex);
        }

        // remove from the circular buffer
        Reservation request = queue[queue_front];
        queue_front = (queue_front + 1) % QUEUE_CAPACITY;
        queue_count--;

        printf("Staff: pciked up reservation %d for book %d (queue size: %d)\n", request.reservation_id, request.book_id, queue_count);

    // wake up a producer that may be waiting on a full queue
    pthread_cond_signal(&queue_not_full);

    pthread_mutex_unlock(&shared_mutex);

    // simulate the time it takes staff to process a reservation done outside the lock so submission is not blocked while processing
    sleep(CONSUME_DELAY);

    // even book ids are available, odd book ids are not
    int approved = (request.book_id % 2 == 0);

    pthread_mutex_lock(&shared_mutex);

    total_processed++;
    if(approved)
    {
        total_approved++;
        printf("Staff: reservation with ID %d APPROVED (book %d is available)\n", request.reservation_id, request.book_id);
    } else
    {
        total_rejected++;
        printf("Staff: reservation with ID %d is REJECTED (book %d is unavailable)\n", request.reservation_id, request.book_id);
    }

    // last reservation processed, tell the monitor it can stop now :)
    if(total_processed == TOTAL_RESERVATIONS)
    {
        all_done = 1;
    }

    pthread_mutex_unlock(&shared_mutex);
    }

    return NULL;
}

// monitoring thread: reports system statistics every few seconds
void* monitor_reservations(void* arg)
{
    int done;
    do
    {
        sleep(MONITOR_INTERVAL);

        // lock before reading any shared statistic or queue size
        pthread_mutex_lock(&shared_mutex);

        printf("\nMonitor: submitted: %d, processed: %d, approved: %d, rejected: %d, queue size: %d\n\n", total_submitted, total_processed, total_approved, total_rejected, queue_count);

        done = all_done;

        pthread_mutex_unlock(&shared_mutex);
    }
    while(!done);

    return NULL;
}


int main()
{
    pthread_t producer_thread, consumer_thread, monitor_thread;

    // seed random book id generation
    srand(time(NULL));

    pthread_create(&producer_thread, NULL, produce_reservations, NULL);
    pthread_create(&consumer_thread, NULL, consume_reservations, NULL);
    pthread_create(&monitor_thread, NULL, monitor_reservations, NULL);

    // wait for producer and consumer to finish all 15 reservations
    pthread_join(producer_thread, NULL);
    pthread_join(consumer_thread, NULL);
    // monitor exits on its own once all done is set, join to clean up
    pthread_join(monitor_thread, NULL);

    printf("\nAll %d reservations have been processed. Final report:\n", TOTAL_RESERVATIONS);
    printf("Submitted: %d, Processed: %d. Approved: %d, Rejected: %d\n", total_submitted, total_processed, total_approved, total_rejected);

    // release synchronisation resources
    pthread_mutex_destroy(&shared_mutex);
    pthread_cond_destroy(&queue_not_empty);
    pthread_cond_destroy(&queue_not_full);


    return 0;
}
