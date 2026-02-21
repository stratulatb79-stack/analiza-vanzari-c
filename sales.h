#ifndef SALES_H
#define SALES_H

#include <stddef.h>

/* Dimensiuni maxime pentru câmpurile text. Alegem valori suficient de mari 
pentru a preveni erorile de depășire a memoriei și tăierea accidentală a textului. */
#define MAX_DATE  16
#define MAX_NAME  128
#define MAX_CAT   64
#define MAX_SUB   64
#define MAX_COUN  64
#define MAX_CITY  64

/* Structura unei tranzacții (un rând din CSV).
   Data o păstrăm deja descompusă (zi/lună/an) ca să putem agrega ușor pe luni. */
typedef struct {
    int year, month, day;
    int product_id;

    char product_name[MAX_NAME];
    char category[MAX_CAT];
    char subcategory[MAX_SUB];

    double unit_price;
    int quantity;

    char country[MAX_COUN];
    char city[MAX_CITY];
} Transaction;

/* Tablou dinamic de tranzacții:
   - data: zona de memorie alocată
   - size: câte elemente sunt folosite
   - capacity: câte elemente încap în zona alocată */
typedef struct {
    Transaction *data;
    size_t size;
    size_t capacity;
} TransactionArray;

/* Citește tranzacțiile din CSV și le stochează în tablou dinamic.
   Returnează 1 la succes, 0 la eroare (fișier inexistent, memorie insuficientă etc.). */
int  load_transactions_csv(const char *filename, TransactionArray *arr);

/* Eliberează memoria alocată tabloului dinamic. */
void free_transactions(TransactionArray *arr);

/* Rapoarte (cele 5 întrebări de business). */
void report_monthly_revenue(const TransactionArray *arr);
void report_top5_products_by_revenue(const TransactionArray *arr);
void report_sales_distribution_by_category(const TransactionArray *arr);
void report_best_city_per_country(const TransactionArray *arr);
void report_monthly_trends_by_subcategory(const TransactionArray *arr);

#endif 