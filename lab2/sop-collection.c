#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define ERR(source) (perror(source), fprintf(stderr, "%s:%d\n", __FILE__, __LINE__), kill(0, SIGKILL), exit(EXIT_FAILURE))

#define ITER_COUNT 25

volatile sig_atomic_t last_signal = 0;

void sig_handler(int sig) { last_signal = sig; }
ssize_t bulk_read(int fd, char* buf, size_t count)
{
    ssize_t c;
    ssize_t len = 0;
    do
    {
        c = TEMP_FAILURE_RETRY(read(fd, buf, count));
        if (c < 0)
            return c;
        if (c == 0)
            return len;  // EOF
        buf += c;
        len += c;
        count -= c;
    } while (count > 0);
    return len;
}

ssize_t bulk_write(int fd, char* buf, size_t count)
{
    ssize_t c;
    ssize_t len = 0;
    do
    {
        c = TEMP_FAILURE_RETRY(write(fd, buf, count));
        if (c < 0)
            return c;
        buf += c;
        len += c;
        count -= c;
    } while (count > 0);
    return len;
}

void sethandler(void (*f)(int), int sigNo)
{
    struct sigaction act;
    memset(&act, 0, sizeof(struct sigaction));
    act.sa_handler = f;
    if (-1 == sigaction(sigNo, &act, NULL))
        ERR("sigaction");
}

void ms_sleep(unsigned int milli)
{
    time_t sec = (int)(milli / 1000);
    milli = milli - (sec * 1000);
    struct timespec ts = {0};
    ts.tv_sec = sec;
    ts.tv_nsec = milli * 1000000L;
    if (TEMP_FAILURE_RETRY(nanosleep(&ts, &ts)))
        ERR("nanosleep");
}

void usage(int argc, char* argv[])
{
    printf("%s n\n", argv[0]);
    printf("\t1 <= n <= 4 -- number of moneyboxes\n");
    exit(EXIT_FAILURE);
}

void collection_box_work()
{
    printf("[%d] Collection Box Opened\n", getpid());
    char path[64];
    snprintf(path, sizeof(path), "skarbona_%d", getpid());
    int fd = open(path, O_CREAT, 0666);
    if(fd==-1) {ERR("open");}
    if(close(fd)==-1) {ERR("close");}
    
}
void create_collection_boxes(int n, pid_t * collection_pids)
{
    for(int i=0; i<n; i++)
    {
        pid_t pid = fork();
        if(pid<0) {ERR("fork()"); }
        else if(pid==0)
        {
            collection_box_work();
            exit(EXIT_SUCCESS);
        }
        else
        {
            collection_pids[i]=pid;
        }
    }
}

void donor_work()
{
    sethandler(sig_handler, SIGUSR1);
    sethandler(sig_handler, SIGUSR2);
    sethandler(sig_handler, SIGPIPE);
    sethandler(sig_handler, SIGINT);

    sigset_t mask, oldmask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    sigaddset(&mask, SIGUSR2);
    sigaddset(&mask, SIGPIPE);
    sigaddset(&mask, SIGINT);
    sigprocmask(SIG_BLOCK, &mask, &oldmask);

    sigsuspend(&oldmask);
    sigprocmask(SIG_SETMASK, &oldmask, NULL);

    int box_nr;
    switch (last_signal)
    {
        case SIGUSR1: box_nr = 0; break;
        case SIGUSR2: box_nr = 1; break;
        case SIGPIPE: box_nr = 2; break;
        case SIGINT:  box_nr = 3; break;
        default: exit(EXIT_FAILURE);
    }
    printf("[%d] Directed to box no %d\n",getpid(), box_nr);
}
void create_donors(pid_t* donor_pids)
{
    for(int i=0; i<ITER_COUNT; i++)
    {
        pid_t pid = fork();
        if(pid<0) {ERR("fork()"); }
        else if(pid==0)
        {
            donor_work();
            exit(EXIT_SUCCESS);
        }
        else
        {
            donor_pids[i]=pid;
            ms_sleep(100);

            int r = rand() % 4;
            int sigs[] = { SIGUSR1, SIGUSR2, SIGPIPE, SIGINT };
            kill(pid, sigs[r]);
            waitpid(pid, NULL, 0);

        }
    }
}
int main(int argc, char* argv[])
{
    srand(time(NULL));
    if(argc!=2){usage(argc, argv);}
    int n = atoi(argv[1]);
    if(n<1 || n>4){usage(argc, argv);}
    pid_t *collection_pids = malloc(sizeof(pid_t)*n);
    pid_t* donor_pids = malloc(sizeof(pid_t)*ITER_COUNT);
    create_collection_boxes(n,collection_pids);
    create_donors(donor_pids);
    for (int i = 0; i < n; i++)
    {
        waitpid(collection_pids[i], NULL, 0);
    }
    printf("Collection Ended\n");   
    free(donor_pids);
    free(collection_pids);
    
    return EXIT_SUCCESS;
}