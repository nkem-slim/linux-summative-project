#include <stdio.h>

double starting_balance = 100000.00;

typedef struct {
    int id;
    float amount;
    enum {
        WITHDRAWAL,
        DEPOSIT
    } transaction_type ;
} Transaction;

int main()
{


    return 0;
}
