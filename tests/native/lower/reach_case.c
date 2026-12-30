/* Rejection case of tests/native/lower/bounds_run.py: one object reached
 * through another. Not a program for Borland: what it reads past an object
 * depends on where the linker put the next one. Each line of main that
 * must be reported when the program runs has "report" in its comment; the
 * others must not be. "report twice": two indexes that leave, each named
 * once however often it comes. */
#include <stdio.h>
#include <string.h>

int first[4] = { 1, 2, 3, 4 };
int second[4] = { 5, 6, 7, 8 };
struct Pair { char name[6]; int value; } pairs[3];
int *start = first;
int count = 6;
int *pool;
char text[8];

int sum(int *values, int n)
{
    int i, total = 0;

    for (i = 0; i < n; i++)
        total += values[i];                     /* report (second call) */
    return total;
}

int main(void)
{
    int i = count;
    char *bytes;

    pool = second;
    printf("%d\n", sum(start, 4));
    printf("%d\n", sum(start, i));
    printf("%d\n", first[i - 3]);
    printf("%d\n", first[i - 1]);               /* report */
    printf("%d\n", start + (i - 2) == second);
    printf("%d\n", *(start + i) == 0);          /* report */
    printf("%d\n", ((char *)first)[i + 1]);
    printf("%d\n", ((char *)first)[i + 2]);     /* report */
    printf("%d\n", pool[i - 3]);
    printf("%d\n", pool[i - 2]);                /* report */
    for (i = 0; i < 3; i++)
        printf("%d\n", pool[4 + i % 2]);        /* report twice: 4, 5 and 4 again */
    i = count;
    bytes = (char *)&pairs[1].value;
    printf("%d\n", bytes[i - 5]);
    printf("%d\n", (&pairs[2].value)[i - 5]);   /* report */
    memset(text, 0, i + 2);
    memset(text, 0, i + 3);                     /* report */
    memcpy(start, second, i + 2);
    memcpy(start, second, i + 3);               /* report */
    return 0;
}

/* Never called: what the translator must name from the text alone. Each
 * line has the kind it must be named with; a line without one, none. */
int survey(int n, int *far_one)
{
    int i, total = 0;
    int *row = second;
    char *bytes = (char *)first;

    total += first[3];
    total += first[4];                          /* survey: constant index outside the array */
    total += first[-1];                         /* survey: constant index outside the array */
    for (i = 0; i < 4; i++) total += first[i];
    for (i = 0; i <= 4; i++) total += first[i]; /* survey: loop bound above the array */
    for (i = 0; i < 4; i++) total += first[i + 1]; /* survey: loop bound above the array */
    for (i = 0; i < 4; i++) total += first[i - 1]; /* survey: loop bound below the array */
    for (i = 3; i >= 0; i--) total += first[i];
    for (i = 4; i > 0; i--) total += first[i];  /* survey: loop bound above the array */
    for (i = 0; i < 4 && first[i]; i++) total++;
    for (i = 0; first[i] && i < 4; i++) total++; /* survey: loop bound above the array */
    total += row[3];
    total += row[4];                            /* survey: constant index outside the object */
    total += bytes[n];                          /* survey: object cast to another type and indexed */
    total += (&count)[n];                       /* survey: address of an object indexed */
    total += far_one[-1];                       /* survey: negative constant index on a pointer */
    total += far_one[n];
    total += *(first + 4 - 1);
    total += *(first + 5 - 2);                  /* survey: pointer arithmetic that leaves the object */
    total += *(first - 1 + 1);                  /* survey: pointer arithmetic that leaves the object */
    memset(text, 0, 8);
    memset(text, 0, 9);                         /* survey: run longer than the object */
    memset(text + 4, 0, 5);                     /* survey: run longer than the object */
    memset(text + n, 0, 8);                     /* survey: run as long as the object from a variable offset */
    memset(text + n, 0, 2);                     /* survey: run from a variable offset in an object */
    memset(&pairs[0].name, 0, 6);
    memset(&pairs[0].name, 0, n);               /* survey: run of variable length from the address of a member */
    total += pool[3];
    total += pool[4];                           /* survey: constant index outside the dimension of a pointer */
    for (i = 0; i < 5; i++) total += pool[i];   /* survey: loop bound above the dimension of a pointer */
    return total;
}
