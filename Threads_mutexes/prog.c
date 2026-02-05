#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

/* --- Signal flags (simple assignments only in handlers) --- */
static volatile sig_atomic_t got_usr1 = 0;
static volatile sig_atomic_t got_usr2 = 0;
static volatile sig_atomic_t got_int  = 0;

static void sigusr1_handler(int sig) { (void)sig; got_usr1 = 1; }
static void sigusr2_handler(int sig) { (void)sig; got_usr2 = 1; }
static void sigint_handler (int sig) { (void)sig; got_int  = 1; }

static void msleep(int ms) { usleep((useconds_t)ms * 1000u); }

static void usage(const char *prog) {
    fprintf(stderr, "USAGE: %s n p   where 8<=n<=256 and 1<=p<=16\n", prog);
    exit(EXIT_FAILURE);
}

static void die_errno(const char *msg) {
    perror(msg);
    exit(EXIT_FAILURE);
}

/* --- Worker argument structs --- */
typedef struct {
    int a, b;
    int n;
    int *array;
    pthread_mutex_t *mutexes;
} invert_args_t;

typedef struct {
    int n;
    int *array;
    pthread_mutex_t *mutexes;
} print_args_t;

static void* invert_thread(void *arg) {
    invert_args_t *x = (invert_args_t*)arg;

    int i = 0;
    while (x->a + i < x->b - i) {
        int left  = x->a + i;
        int right = x->b - i;

        int first  = (left < right) ? left : right;
        int second = (left < right) ? right : left;

        pthread_mutex_lock(&x->mutexes[first]);
        pthread_mutex_lock(&x->mutexes[second]);

        int tmp       = x->array[left];
        x->array[left]  = x->array[right];
        x->array[right] = tmp;

        pthread_mutex_unlock(&x->mutexes[second]);
        pthread_mutex_unlock(&x->mutexes[first]);

        msleep(5);
        i++;
    }

    free(x);
    return NULL;
}

static void* print_thread(void *arg) {
    print_args_t *x = (print_args_t*)arg;

    /* Lock whole array (all element mutexes) */
    for (int i = 0; i < x->n; i++) {
        pthread_mutex_lock(&x->mutexes[i]);
    }

    /* Print a consistent snapshot */
    for (int i = 0; i < x->n; i++) {
        printf("%d%c", x->array[i], (i + 1 == x->n) ? '\n' : ' ');
    }
    fflush(stdout);

    /* Unlock */
    for (int i = x->n - 1; i >= 0; i--) {
        pthread_mutex_unlock(&x->mutexes[i]);
    }

    free(x);
    return NULL;
}

int main(int argc, char **argv) {
    if (argc != 3) usage(argv[0]);

    int n = atoi(argv[1]);
    int p = atoi(argv[2]);
    if (n < 8 || n > 256) usage(argv[0]);
    if (p < 1 || p > 16)  usage(argv[0]);

    int *array = malloc((size_t)n * sizeof(int));
    if (!array) die_errno("malloc(array)");
    for (int i = 0; i < n; i++) array[i] = i;

    /* One mutex per array element */
    pthread_mutex_t *mutexes = malloc((size_t)n * sizeof(pthread_mutex_t));
    if (!mutexes) die_errno("malloc(mutexes)");
    for (int i = 0; i < n; i++) {
        if (pthread_mutex_init(&mutexes[i], NULL) != 0) die_errno("pthread_mutex_init");
    }

    /* Up to p concurrent worker threads (both invert + print are workers) */
    pthread_t *workers = malloc((size_t)p * sizeof(pthread_t));
    if (!workers) die_errno("malloc(workers)");
    int worker_count = 0;

    srand((unsigned)time(NULL));

    /* Install signal handlers */
    struct sigaction sa1 = {0}, sa2 = {0}, sai = {0};
    sigemptyset(&sa1.sa_mask);
    sigemptyset(&sa2.sa_mask);
    sigemptyset(&sai.sa_mask);
    sa1.sa_handler = sigusr1_handler;
    sa2.sa_handler = sigusr2_handler;
    sai.sa_handler = sigint_handler;

    if (sigaction(SIGUSR1, &sa1, NULL) != 0) die_errno("sigaction(SIGUSR1)");
    if (sigaction(SIGUSR2, &sa2, NULL) != 0) die_errno("sigaction(SIGUSR2)");
    if (sigaction(SIGINT,  &sai, NULL) != 0) die_errno("sigaction(SIGINT)");

    /*
      Recommended pattern: block signals during “normal execution”,
      then use sigsuspend() to atomically wait with signals unblocked.
    */
    sigset_t block_set, empty_set, old_set;
    sigemptyset(&block_set);
    sigaddset(&block_set, SIGUSR1);
    sigaddset(&block_set, SIGUSR2);
    sigaddset(&block_set, SIGINT);

    sigemptyset(&empty_set);

    if (sigprocmask(SIG_BLOCK, &block_set, &old_set) != 0) die_errno("sigprocmask");

    while (1) {
        for (int i = 0; i < worker_count; i++) {
            if (pthread_tryjoin_np(workers[i], NULL) == 0) {
                workers[i] = workers[worker_count - 1];
                worker_count--;
                i--;
            }
        }

        if (got_int) {
            got_int = 0;
            break;
        }

        if (got_usr1) {
            got_usr1 = 0;

            if (worker_count == p) {
                printf("All thread busy, aborting request\n");
                fflush(stdout);
            } else {
                int a = rand() % n;
                int b = rand() % n;
                while (b == a) b = rand() % n;
                if (a > b) { int t = a; a = b; b = t; } /* ensure a < b */

                invert_args_t *args = malloc(sizeof(*args));
                if (!args) die_errno("malloc(invert_args)");
                *args = (invert_args_t){
                    .a = a, .b = b, .n = n,
                    .array = array,
                    .mutexes = mutexes
                };

                if (pthread_create(&workers[worker_count], NULL, invert_thread, args) != 0) {
                    free(args);
                    die_errno("pthread_create(invert)");
                }
                worker_count++;
            }
        }

        if (got_usr2) {
            got_usr2 = 0;

            if (worker_count == p) {
                printf("All thread busy, aborting request\n");
                fflush(stdout);
            } else {
                print_args_t *args = malloc(sizeof(*args));
                if (!args) die_errno("malloc(print_args)");
                *args = (print_args_t){
                    .n = n,
                    .array = array,
                    .mutexes = mutexes
                };

                if (pthread_create(&workers[worker_count], NULL, print_thread, args) != 0) {
                    free(args);
                    die_errno("pthread_create(print)");
                }
                worker_count++;
            }
        }

        /*
          Wait for next signal.
          While suspended, mask is empty_set => SIGUSR1/SIGUSR2/SIGINT can arrive.
        */
        sigsuspend(&empty_set);
    }

    for (int i = 0; i < worker_count; i++) {
        pthread_join(workers[i], NULL);
    }

    sigprocmask(SIG_SETMASK, &old_set, NULL);

    for (int i = 0; i < n; i++) pthread_mutex_destroy(&mutexes[i]);
    free(mutexes);
    free(workers);
    free(array);

    return 0;
}
