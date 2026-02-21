#include "sales.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* Elimină spații și caractere de final de linie (\n, \r) dintr-un șir.
   Este util după citirea câmpurilor din CSV. */
static void trim_inplace(char *s) {
    if (!s) return;

    size_t n = strlen(s);

    /* Curățăm la final: spații, \n, \r */
    while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || isspace((unsigned char)s[n - 1])))
        s[--n] = '\0';

    /* Curățăm la început: spații */
    size_t i = 0;
    while (s[i] && isspace((unsigned char)s[i])) i++;

    if (i) memmove(s, s + i, strlen(s + i) + 1);
}

/* Parsează data dintr-un șir.
   Acceptă: DD/MM/YYYY sau YYYY-MM-DD (tolerăm și '.' sau '/' ca separator).
   Returnează 1 dacă a reușit, 0 dacă formatul e invalid. */
static int parse_date(const char *src, int *d, int *m, int *y) {
    if (!src || !*src) return 0;

    int a = 0, b = 0, c = 0;
    char sep1 = 0, sep2 = 0;

    /* Citim 3 numere separate de doi separatori (ex: 2024-01-31 sau 31/01/2024) */
    if (sscanf(src, "%d%c%d%c%d", &a, &sep1, &b, &sep2, &c) != 5) return 0;
    if (!((sep1 == '-' || sep1 == '/' || sep1 == '.') && sep1 == sep2)) return 0;

    /* Caz 1: YYYY-MM-DD */
    if (a >= 1900 && a <= 2100 && b >= 1 && b <= 12 && c >= 1 && c <= 31) {
        *y = a; *m = b; *d = c;
        return 1;
    }

    /* Caz 2: DD/MM/YYYY */
    if (c >= 1900 && c <= 2100 && b >= 1 && b <= 12 && a >= 1 && a <= 31) {
        *d = a; *m = b; *y = c;
        return 1;
    }

    return 0;
}

/* Venitul unei tranzacții = preț unitar * cantitate. */
static double revenue_of(const Transaction *t) {
    return t->unit_price * (double)t->quantity;
}

/* Împarte o linie CSV în câmpuri.
   Suport minim pentru ghilimele:
   - virgula dintre ghilimele nu separă câmpuri
   - ghilimele duble "" în interior se interpretează ca un caracter " */
static int csv_split_line(const char *line, char out[][256], int max_fields) {
    int f = 0;
    int in_quotes = 0;
    size_t j = 0;

    if (!line || !*line) return 0;

    for (const char *p = line; ; ++p) {
        char ch = *p;

        if (f >= max_fields) break;

        if (ch == '"') {
            /* Dacă suntem în interiorul ghilimelelor și următorul caracter este tot ",
            atunci reprezintă un caracter " propriu-zis, nu închiderea șirului. */
            if (in_quotes && p[1] == '"') {
                if (j < 255) out[f][j++] = '"';
                ++p; /* sărim peste al doilea " */
            } else {
                in_quotes = !in_quotes; /* intrăm/ieșim din zona citată */
            }
        } else if ((ch == ',' || ch == '\0' || ch == '\n' || ch == '\r') && !in_quotes) {
            /* Am ajuns la finalul câmpului (virgulă sau final de linie) */
            out[f][j] = '\0';
            trim_inplace(out[f]);
            f++;
            j = 0;

            if (ch == '\0' || ch == '\n' || ch == '\r') break; /* s-a terminat linia */
        } else {
            /* Caracter normal din câmp */
            if (j < 255) out[f][j++] = ch;
        }
    }

    return f;
}

/* Verifică dacă tabloul are suficient spațiu pentru numărul necesar de elemente.
   Dacă nu are, realocă (de regulă dublăm capacitatea). */
static int ensure_capacity(TransactionArray *arr, size_t need) {
    if (arr->capacity >= need) return 1;

    size_t newcap = (arr->capacity == 0) ? 1024 : arr->capacity;
    while (newcap < need) newcap *= 2;

    Transaction *p = (Transaction*)realloc(arr->data, newcap * sizeof(Transaction));
    if (!p) return 0;

    arr->data = p;
    arr->capacity = newcap;
    return 1;
}

/* Inițializează un tablou dinamic gol. */
static void arr_init(TransactionArray *arr) {
    arr->data = NULL;
    arr->size = 0;
    arr->capacity = 0;
}

/* Adaugă o tranzacție în tablou, crescând capacitatea dacă e nevoie. */
static int arr_push(TransactionArray *arr, const Transaction *t) {
    if (!ensure_capacity(arr, arr->size + 1)) return 0;
    arr->data[arr->size++] = *t;
    return 1;
}

/* Citește fișierul CSV și construiește tabloul dinamic de tranzacții. */
int load_transactions_csv(const char *filename, TransactionArray *arr) {
    if (!filename || !arr) return 0;

    arr_init(arr);

    FILE *fp = fopen(filename, "r");
    if (!fp) return 0;

    char line[4096];

    /* Prima linie este header (numele coloanelor); o citim și o ignorăm. */
    if (!fgets(line, (int)sizeof(line), fp)) {
        fclose(fp);
        return 0;
    }

    while (fgets(line, (int)sizeof(line), fp)) {
        /* Avem 9 coloane conform cerinței */
        char fields[9][256] = {{0}};
        int n = csv_split_line(line, fields, 9);

        /* Dacă linia nu are toate câmpurile, o ignorăm. */
        if (n < 9) continue;

        Transaction t;
        memset(&t, 0, sizeof(t));

        /* Parsăm data și extragem zi/lună/an pentru agregări. */
        int d = 0, m = 0, y = 0;
        if (!parse_date(fields[0], &d, &m, &y)) continue;
        t.day = d; t.month = m; t.year = y;

        /* Conversii numerice */
        t.product_id = atoi(fields[1]);
        t.unit_price = strtod(fields[5], NULL);
        t.quantity = atoi(fields[6]);

        /* Copiem câmpurile text în structura tranzacției */
        strncpy(t.product_name, fields[2], sizeof(t.product_name) - 1);
        strncpy(t.category, fields[3], sizeof(t.category) - 1);
        strncpy(t.subcategory, fields[4], sizeof(t.subcategory) - 1);
        strncpy(t.country, fields[7], sizeof(t.country) - 1);
        strncpy(t.city, fields[8], sizeof(t.city) - 1);

        /* Adăugăm tranzacția în tabloul dinamic */
        if (!arr_push(arr, &t)) {
            fclose(fp);
            free_transactions(arr);
            return 0;
        }
    }

    fclose(fp);
    return 1;
}

/* Eliberarea memoriei tabloului dinamic. */
void free_transactions(TransactionArray *arr) {
    if (!arr) return;

    free(arr->data);
    arr->data = NULL;
    arr->size = 0;
    arr->capacity = 0;
}

/* În continuare: structuri de agregare (sumare) pentru rapoarte.
   Se folosește un tablou dinamic și identificarea elementelor prin căutare liniară. */

typedef struct {
    int year, month;
    double revenue;
} MonthAgg;

typedef struct {
    int product_id;
    char product_name[MAX_NAME];
    double revenue;
    long quantity;
} ProductAgg;

typedef struct {
    char category[MAX_CAT];
    double revenue;
    long quantity;
} CategoryAgg;

typedef struct {
    char country[MAX_COUN];
    char city[MAX_CITY];
    double revenue;
} CountryCityAgg;

typedef struct {
    char subcategory[MAX_SUB];
    int year, month;
    double revenue;
} SubcatMonthAgg;

/* Căutări în vectori de agregare (liniar). */
static int find_month(MonthAgg *a, int n, int y, int m) {
    for (int i = 0; i < n; i++)
        if (a[i].year == y && a[i].month == m) return i;
    return -1;
}

static int find_product(ProductAgg *a, int n, int pid) {
    for (int i = 0; i < n; i++)
        if (a[i].product_id == pid) return i;
    return -1;
}

static int find_category(CategoryAgg *a, int n, const char *cat) {
    for (int i = 0; i < n; i++)
        if (strcmp(a[i].category, cat) == 0) return i;
    return -1;
}

static int find_country_city(CountryCityAgg *a, int n, const char *country, const char *city) {
    for (int i = 0; i < n; i++)
        if (strcmp(a[i].country, country) == 0 && strcmp(a[i].city, city) == 0) return i;
    return -1;
}

static int find_subcat_month(SubcatMonthAgg *a, int n, const char *sub, int y, int m) {
    for (int i = 0; i < n; i++)
        if (a[i].year == y && a[i].month == m && strcmp(a[i].subcategory, sub) == 0) return i;
    return -1;
}

/* Funcții de comparare pentru qsort. */
static int cmp_month_asc(const void *p, const void *q) {
    const MonthAgg *a = (const MonthAgg*)p;
    const MonthAgg *b = (const MonthAgg*)q;
    if (a->year != b->year) return (a->year < b->year) ? -1 : 1;
    if (a->month != b->month) return (a->month < b->month) ? -1 : 1;
    return 0;
}

static int cmp_prod_rev_desc(const void *p, const void *q) {
    const ProductAgg *a = (const ProductAgg*)p;
    const ProductAgg *b = (const ProductAgg*)q;
    if (a->revenue < b->revenue) return 1;
    if (a->revenue > b->revenue) return -1;
    return 0;
}

static int cmp_cat_rev_desc(const void *p, const void *q) {
    const CategoryAgg *a = (const CategoryAgg*)p;
    const CategoryAgg *b = (const CategoryAgg*)q;
    if (a->revenue < b->revenue) return 1;
    if (a->revenue > b->revenue) return -1;
    return 0;
}

static int cmp_country_asc(const void *p, const void *q) {
    const CountryCityAgg *a = (const CountryCityAgg*)p;
    const CountryCityAgg *b = (const CountryCityAgg*)q;
    return strcmp(a->country, b->country);
}

static int cmp_subcat_then_month(const void *p, const void *q) {
    const SubcatMonthAgg *a = (const SubcatMonthAgg*)p;
    const SubcatMonthAgg *b = (const SubcatMonthAgg*)q;
    int c = strcmp(a->subcategory, b->subcategory);
    if (c != 0) return c;
    if (a->year != b->year) return (a->year < b->year) ? -1 : 1;
    if (a->month != b->month) return (a->month < b->month) ? -1 : 1;
    return 0;
}

/* Raport 1: venitul total pe fiecare lună (cheie: an + lună). */
void report_monthly_revenue(const TransactionArray *arr) {
    if (!arr || arr->size == 0) {
        printf("\n[1] Venit lunar: nu exista date.\n");
        return;
    }

    int cap = 64, n = 0;
    MonthAgg *m = (MonthAgg*)malloc((size_t)cap * sizeof(MonthAgg));
    if (!m) return;

    /* Agregare: pentru fiecare tranzacție, adunăm venitul în luna corespunzătoare. */
    for (size_t i = 0; i < arr->size; i++) {
        const Transaction *t = &arr->data[i];
        double rev = revenue_of(t);

        int idx = find_month(m, n, t->year, t->month);
        if (idx < 0) {
            /* Nu există încă element pentru această lună, deci îl creăm. */
            if (n == cap) {
                cap *= 2;
                MonthAgg *p = (MonthAgg*)realloc(m, (size_t)cap * sizeof(MonthAgg));
                if (!p) { free(m); return; }
                m = p;
            }
            m[n].year = t->year;
            m[n].month = t->month;
            m[n].revenue = rev;
            n++;
        } else {
            /* Există deja, deci cumulăm venitul. */
            m[idx].revenue += rev;
        }
    }

    /* Sortăm cronologic ca să afișăm în ordine. */
    qsort(m, (size_t)n, sizeof(MonthAgg), cmp_month_asc);

    printf("\n[1] Venitul total generat in fiecare luna\n");
    printf("-------------------------------------------------\n");
    printf("%-10s | %15s\n", "Luna", "Venit");
    printf("-------------------------------------------------\n");
    for (int i = 0; i < n; i++) {
        printf("%04d-%02d   | %15.2f\n", m[i].year, m[i].month, m[i].revenue);
    }
    printf("-------------------------------------------------\n");

    free(m);
}

/* Raport 2: top 5 produse după venitul generat. */
void report_top5_products_by_revenue(const TransactionArray *arr) {
    if (!arr || arr->size == 0) {
        printf("\n[2] Top produse: nu exista date.\n");
        return;
    }

    int cap = 256, n = 0;
    ProductAgg *p = (ProductAgg*)malloc((size_t)cap * sizeof(ProductAgg));
    if (!p) return;

    /* Agregăm venitul pe fiecare product_id. */
    for (size_t i = 0; i < arr->size; i++) {
        const Transaction *t = &arr->data[i];
        double rev = revenue_of(t);

        int idx = find_product(p, n, t->product_id);
        if (idx < 0) {
            /* Produs nou -> îl introducem în lista de agregate. */
            if (n == cap) {
                cap *= 2;
                ProductAgg *tmp = (ProductAgg*)realloc(p, (size_t)cap * sizeof(ProductAgg));
                if (!tmp) { free(p); return; }
                p = tmp;
            }
            p[n].product_id = t->product_id;
            strncpy(p[n].product_name, t->product_name, sizeof(p[n].product_name) - 1);
            p[n].product_name[sizeof(p[n].product_name) - 1] = '\0';
            p[n].revenue = rev;
            p[n].quantity = t->quantity;
            n++;
        } else {
            /* Produs existent -> cumulăm. */
            p[idx].revenue += rev;
            p[idx].quantity += t->quantity;
        }
    }

    /* Sortăm descrescător după venit și luăm primele 5. */
    qsort(p, (size_t)n, sizeof(ProductAgg), cmp_prod_rev_desc);

    printf("\n[2] Primele 5 produse cel mai bine vandute (dupa venit)\n");
    printf("--------------------------------------------------------------------------\n");
    printf("%-10s | %-30s | %12s | %10s\n", "ProdID", "Nume produs", "Venit", "Cant.");
    printf("--------------------------------------------------------------------------\n");
    int top = (n < 5) ? n : 5;
    for (int i = 0; i < top; i++) {
        printf("%-10d | %-30.30s | %12.2f | %10ld\n",
               p[i].product_id, p[i].product_name, p[i].revenue, p[i].quantity);
    }
    printf("--------------------------------------------------------------------------\n");

    free(p);
}

/* Raport 3: distribuția vânzărilor pe categorii (venit și procent din total). */
void report_sales_distribution_by_category(const TransactionArray *arr) {
    if (!arr || arr->size == 0) {
        printf("\n[3] Distributie pe categorii: nu exista date.\n");
        return;
    }

    int cap = 64, n = 0;
    CategoryAgg *c = (CategoryAgg*)malloc((size_t)cap * sizeof(CategoryAgg));
    if (!c) return;

    double total = 0.0;

    for (size_t i = 0; i < arr->size; i++) {
        const Transaction *t = &arr->data[i];
        double rev = revenue_of(t);
        total += rev;

        int idx = find_category(c, n, t->category);
        if (idx < 0) {
            if (n == cap) {
                cap *= 2;
                CategoryAgg *tmp = (CategoryAgg*)realloc(c, (size_t)cap * sizeof(CategoryAgg));
                if (!tmp) { free(c); return; }
                c = tmp;
            }
            strncpy(c[n].category, t->category, sizeof(c[n].category) - 1);
            c[n].category[sizeof(c[n].category) - 1] = '\0';
            c[n].revenue = rev;
            c[n].quantity = t->quantity;
            n++;
        } else {
            c[idx].revenue += rev;
            c[idx].quantity += t->quantity;
        }
    }

    /* Sortăm categoriile descrescător după venit. */
    qsort(c, (size_t)n, sizeof(CategoryAgg), cmp_cat_rev_desc);

    printf("\n[3] Distributia vanzarilor pe categorii\n");
    printf("---------------------------------------------------------------------------------\n");
    printf("%-25s | %12s | %10s | %10s\n", "Categorie", "Venit", "Cant.", "Pondere");
    printf("---------------------------------------------------------------------------------\n");
    for (int i = 0; i < n; i++) {
        double pct = (total > 0.0) ? (c[i].revenue / total * 100.0) : 0.0;
        printf("%-25.25s | %12.2f | %10ld | %9.2f%%\n",
               c[i].category, c[i].revenue, c[i].quantity, pct);
    }
    printf("---------------------------------------------------------------------------------\n");

    free(c);
}

/* Raport 4: pentru fiecare țară, orașul cu venitul total cel mai mare. */
void report_best_city_per_country(const TransactionArray *arr) {
    if (!arr || arr->size == 0) {
        printf("\n[4] Orase top per tara: nu exista date.\n");
        return;
    }

    int cap = 256, n = 0;
    CountryCityAgg *cc = (CountryCityAgg*)malloc((size_t)cap * sizeof(CountryCityAgg));
    if (!cc) return;

    /* Pasul 1: agregare pe cheie compusă (țară, oraș). */
    for (size_t i = 0; i < arr->size; i++) {
        const Transaction *t = &arr->data[i];
        double rev = revenue_of(t);

        int idx = find_country_city(cc, n, t->country, t->city);
        if (idx < 0) {
            if (n == cap) {
                cap *= 2;
                CountryCityAgg *tmp = (CountryCityAgg*)realloc(cc, (size_t)cap * sizeof(CountryCityAgg));
                if (!tmp) { free(cc); return; }
                cc = tmp;
            }
            strncpy(cc[n].country, t->country, sizeof(cc[n].country) - 1);
            cc[n].country[sizeof(cc[n].country) - 1] = '\0';
            strncpy(cc[n].city, t->city, sizeof(cc[n].city) - 1);
            cc[n].city[sizeof(cc[n].city) - 1] = '\0';
            cc[n].revenue = rev;
            n++;
        } else {
            cc[idx].revenue += rev;
        }
    }

    /* Pasul 2: sortăm după țară, ca să putem grupa ușor. */
    qsort(cc, (size_t)n, sizeof(CountryCityAgg), cmp_country_asc);

    /* Pasul 3: pentru fiecare grup (aceeași țară), găsim orașul cu venitul maxim. */
    printf("\n[4] Orasele cu cele mai mari vanzari pentru fiecare tara\n");
    printf("---------------------------------------------------------------\n");
    printf("%-20s | %-20s | %12s\n", "Tara", "Oras top", "Venit");
    printf("---------------------------------------------------------------\n");

    int i = 0;
    while (i < n) {
        int j = i;
        int best = i;

        while (j < n && strcmp(cc[j].country, cc[i].country) == 0) {
            if (cc[j].revenue > cc[best].revenue) best = j;
            j++;
        }

        printf("%-20.20s | %-20.20s | %12.2f\n",
               cc[best].country, cc[best].city, cc[best].revenue);

        /* Trecem la următoarea țară (următorul grup). */
        i = j;
    }

    printf("---------------------------------------------------------------\n");
    free(cc);
}

/* Raport 5: tendințe lunare pe subcategorii.
   Aici agregăm pe (subcategorie, an, lună) și apoi afișăm în ordine. */
void report_monthly_trends_by_subcategory(const TransactionArray *arr) {
    if (!arr || arr->size == 0) {
        printf("\n[5] Tendinte subcategorii: nu exista date.\n");
        return;
    }

    int cap = 512, n = 0;
    SubcatMonthAgg *sm = (SubcatMonthAgg*)malloc((size_t)cap * sizeof(SubcatMonthAgg));
    if (!sm) return;

    /* Agregare pe (subcategorie, an, lună). */
    for (size_t i = 0; i < arr->size; i++) {
        const Transaction *t = &arr->data[i];
        double rev = revenue_of(t);

        int idx = find_subcat_month(sm, n, t->subcategory, t->year, t->month);
        if (idx < 0) {
            if (n == cap) {
                cap *= 2;
                SubcatMonthAgg *tmp = (SubcatMonthAgg*)realloc(sm, (size_t)cap * sizeof(SubcatMonthAgg));
                if (!tmp) { free(sm); return; }
                sm = tmp;
            }
            strncpy(sm[n].subcategory, t->subcategory, sizeof(sm[n].subcategory) - 1);
            sm[n].subcategory[sizeof(sm[n].subcategory) - 1] = '\0';
            sm[n].year = t->year;
            sm[n].month = t->month;
            sm[n].revenue = rev;
            n++;
        } else {
            sm[idx].revenue += rev;
        }
    }

    /* Sortăm întâi după subcategorie, apoi cronologic. */
    qsort(sm, (size_t)n, sizeof(SubcatMonthAgg), cmp_subcat_then_month);

    printf("\n[5] Tendinte in vanzarile lunare pentru subcategorii (venit)\n");
    printf("Nota: valori agregate pe (Subcategorie, Luna).\n");

    int i = 0;
    while (i < n) {
        const char *sub = sm[i].subcategory;

        printf("\nSubcategorie: %s\n", sub);
        printf("-----------------------------------------\n");
        printf("%-10s | %15s | %s\n", "Luna", "Venit", "Trend");
        printf("-----------------------------------------\n");

        /* Folosim prev ca să comparăm cu luna anterioară în aceeași subcategorie. */
        int j = i;
        double prev = -1.0;

        while (j < n && strcmp(sm[j].subcategory, sub) == 0) {
            const char *trend = "";
            if (prev >= 0.0) {
                if (sm[j].revenue > prev) trend = "UP";
                else if (sm[j].revenue < prev) trend = "DOWN";
                else trend = "SAME";
            }

            printf("%04d-%02d   | %15.2f | %s\n", sm[j].year, sm[j].month, sm[j].revenue, trend);
            prev = sm[j].revenue;
            j++;
        }

        printf("-----------------------------------------\n");
        i = j;
    }

    free(sm);
}