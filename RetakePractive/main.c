#define _XOPEN_SOURCE 700
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>
#include <time.h>
#define ERR(source) (perror(source), fprintf(stderr, "%s:%d\n", __FILE__, __LINE__), exit(EXIT_FAILURE))
#include <semaphore.h>



typedef struct {
    pthread_mutex_t mtx;
    sem_t sem_student;
    sem_t sem_teacher;
    sem_t sem_submit;  // ensures only one student submits at a time


    int current_student;
    int current_stage;
    int current_result;
    
    int active;   // for clean teacher exit later
} shared_data_t;
typedef struct {
    int id;
    int skill_level;
    shared_data_t* shared;
} student_data_t;

void usage(int argc, char** argv)
{
    (void)argc;
    fprintf(stderr, "USAGE: %s 3<=n<=20\n", argv[0]);
    exit(EXIT_FAILURE);
}
void ms_sleep(unsigned int ms_time)
{
    struct timespec ts = {0, ms_time * 1000000};
    while (nanosleep(&ts, &ts))
        ;
}
void* teacher_work(void* arg)
{
    shared_data_t* sd = (shared_data_t*)arg;

    while (1) {
        sem_wait(&sd->sem_student);

        pthread_mutex_lock(&sd->mtx);
        if (!sd->active) {
            pthread_mutex_unlock(&sd->mtx);
            break;
        }

        int sid   = sd->current_student;
        int stage = sd->current_stage;
        int res   = sd->current_result;
        pthread_mutex_unlock(&sd->mtx);

        ms_sleep(20);

        if (res >= 10) {
            printf("STUDENT <%d> FINISHED STAGE <%d>\n", sid, stage);
            res = 1;
        } else {
            printf("STUDENT <%d> - YOU NEED TO FIX STAGE <%d>\n", sid, stage);
            res = 0;
        }

        pthread_mutex_lock(&sd->mtx);
        sd->current_result = res;
        pthread_mutex_unlock(&sd->mtx);

        sem_post(&sd->sem_teacher);
    }
    return NULL;
}


void* student_work(void* arg)
{
    student_data_t* s = (student_data_t*)arg;
    shared_data_t* sd = s->shared;

    int stage = 1;

    while (stage <= 4) {
        int t = rand() % 401 + 100;
        ms_sleep(t);

        int q = rand() % 11;
        int result = q + s->skill_level;

        // ===== STAGE 1 =====
        if (result >= 10) {
            printf("STUDENT <%d>: DONE STAGE <%d>\n", s->id, stage);
            stage++;
            continue;
        } else {
            printf("STUDENT <%d>: FAILED STAGE <%d>\n", s->id, stage);
        }

        // ===== STAGE 2 =====
        pthread_mutex_lock(&sd->mtx);
        sd->current_student = s->id;
        sd->current_stage   = stage;
        sd->current_result  = result;
        pthread_mutex_unlock(&sd->mtx);

        printf("STUDENT <%d>: I WANT TO SUBMIT STAGE <%d>\n", s->id, stage);

        sem_post(&sd->sem_student);
        sem_wait(&sd->sem_teacher);

        pthread_mutex_lock(&sd->mtx);
        int passed = sd->current_result;
        pthread_mutex_unlock(&sd->mtx);
        sem_post(&sd->sem_submit);
        if (passed)
            stage++;
    }

    printf("STUDENT <%d>: I NAILED IT!\n", s->id);
    return NULL;
}


int main(int argc, char **argv) {
    if (argc != 2) usage(argc,argv);
    srand(time(NULL));
    int n=atoi(argv[1]);
    if(n<3 || n>20){usage(argc, argv);}

    pthread_t* teacher_thread=malloc(sizeof(pthread_t));
    pthread_t* student_threads = malloc(sizeof(pthread_t)*n);
    student_data_t* student_data = malloc(sizeof(student_data_t)*n);

    shared_data_t sd;

    pthread_mutex_init(&sd.mtx, NULL);
    sem_init(&sd.sem_student, 0, 0);
    sem_init(&sd.sem_teacher, 0, 0);
    sem_init(&sd.sem_submit, 0, 1);

    sd.active = 1;

    if (pthread_create(teacher_thread, NULL, teacher_work, &sd) != 0)
    {ERR("Teacher create");}
    for(int s=0; s<n; s++)
    {
        student_data[s].skill_level = rand()%7+3;
        student_data[s].id = s;
        student_data[s].shared=&sd;
        if(pthread_create(&student_threads[s], NULL, student_work, &student_data[s])!=0)
        {
            free(student_data);
            free(student_threads);
            free(teacher_thread);
            ERR("Thread Create error");
        }

    }
    
     for(int s=0; s<n; s++)
    {
        if(pthread_join(student_threads[s], NULL)!=0)
        {
            free(student_data);
            free(student_threads);
            free(teacher_thread);
            ERR("Thread Join error");
        }

    }
    pthread_mutex_lock(&sd.mtx);
    sd.active = 0;
    pthread_mutex_unlock(&sd.mtx);

    sem_post(&sd.sem_student);
    pthread_join(*teacher_thread, NULL);

    pthread_mutex_destroy(&sd.mtx);
    sem_destroy(&sd.sem_student);
    sem_destroy(&sd.sem_teacher);

    free(student_data);
    free(student_threads);
    free(teacher_thread);
    return EXIT_SUCCESS;
}