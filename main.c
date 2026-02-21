#include "sales.h"

#include <stdio.h>

int main(int argc, char **argv) {
    const char *fn = NULL;

    /* Dacă utilizatorul a dat numele fișierului ca argument, îl folosim.
       Altfel încercăm un nume implicit: "sales.csv" din folderul curent. */
    if (argc >= 2) {
        fn = argv[1];
    } else {
        fn = "sales.csv";
    }

    TransactionArray arr;

    /* Încărcăm toate tranzacțiile într-un tablou dinamic. */
    if (!load_transactions_csv(fn, &arr)) {
        printf("Eroare: nu pot citi fisierul CSV: %s\n", fn);
        printf("Utilizare: %s <fisier.csv>\n", argv[0]);
        return 1;
    }

    /* Afișăm câte tranzacții au fost citite, ca verificare rapidă. */
    printf("Am incarcat %zu tranzactii din %s\n", arr.size, fn);

    /* Rulăm pe rând rapoartele cerute. */
    report_monthly_revenue(&arr);
    report_top5_products_by_revenue(&arr);
    report_sales_distribution_by_category(&arr);
    report_best_city_per_country(&arr);
    report_monthly_trends_by_subcategory(&arr);

    /* Eliberăm memoria */
    free_transactions(&arr);

    return 0;
}