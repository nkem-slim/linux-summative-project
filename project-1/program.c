#include <stdio.h>
#include <stdlib.h>

#define NUM_TRANSACTIONS 5

double starting_balance = 100000.00;

enum TransactionType
{
    WITHDRAWAL,
    DEPOSIT
};

typedef struct {
    int id;
    float amount;
    enum TransactionType transaction_type;
} Transaction;

// functions definitions
Transaction* create_transactions();
void process_transactions(Transaction* transactions, double* total_deposits, double* total_withdrawals, double* final_balance);
void print_report(Transaction* transactions, double total_deposits, double total_withdrawals, double final_balance);

Transaction* create_transaction()
{
    // memory allocation for defined number of trasaction
    Transaction* transactions = malloc(NUM_TRANSACTIONS * sizeof(Transaction));

    // sample data
    int ids[NUM_TRANSACTIONS] = {1, 2, 3, 4, 5};
    float amounts[NUM_TRANSACTIONS] = {700.00, 12500.50, 2500.00, 7500.00, 4750.50};
    int types[NUM_TRANSACTIONS] = {DEPOSIT, WITHDRAWAL, DEPOSIT, WITHDRAWAL, DEPOSIT};

    int i;
    for(i = 0; i < NUM_TRANSACTIONS; i++)
    {
        transactions[i].id = ids[i];
        transactions[i].amount = amounts[i];
        transactions[i].transaction_type = types[i];
    }

    return transactions;
}

// processing transaction
void process_transactions(Transaction* transactions, double* total_deposits, double* total_withdrawals, double* final_balance)
{
    int i;
    *total_deposits = 0;
    *total_withdrawals = 0;

    // loop through all transactions
    for(i = 0; i < NUM_TRANSACTIONS; i++)
    {
        // conditional to separate deposits from withdrawal
        if(transactions[i].transaction_type == DEPOSIT)
        {
            *total_deposits += transactions[i].amount;
        }
        else
        {
            *total_withdrawals += transactions[i].amount;
        }
    }

    *final_balance = starting_balance + *total_deposits - *total_withdrawals;
}

// display each transaction and the totals
void print_report(Transaction* transactions, double total_deposits, double total_withdrawals, double final_balance)
{
    int i;
    printf("Transaction Report Display\n");
    printf("---------------------------\n");

    for(i = 0; i<NUM_TRANSACTIONS; i++)
    {
        printf("ID: %d, AMount: %.2f, Type: %s\n", transactions[i].id, transactions[i].amount, transactions[i].transaction_type == DEPOSIT ? "Deposit" : "Withdrawal");
    }

    printf("-----------------------\n");
    printf("Total Deposits: %.2f\n", total_deposits);
    printf("Total Withdrawals: %.2f\n", total_withdrawals);
    printf("Final balance: %.2f\n", final_balance);
}

int main()
{
    Transaction* transactions = create_transaction();
    double total_deposits;
    double total_withdrawals;
    double final_balance;

    process_transactions(transactions, &total_deposits, &total_withdrawals, &final_balance);

    print_report(transactions, total_deposits, total_withdrawals, final_balance);
    // free allocated memory
    free(transactions);

    return 0;
}
