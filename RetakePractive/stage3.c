#define _XOPEN_SOURCE 700
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <semaphore.h>

#define ERR(source) (perror(source), fprintf(stderr,"%s:%d\n",__FILE__,__LINE__), exit(EXIT_FAILURE))


typedef struct {
    pthread_mutex_t mtx;

    sem_t sem_student;   // student -> teacher
    sem_t sem_teacher;   // teacher -> student
    sem_t sem_submit;    // only one student submits at a time

    int current_student;
    int current_stage;
    int current_result;

    int time_over;
    int active;

    int grades[20];
    int finished[20];
    int n_students;
} shared_data_t;


typedef struct {
    int id;
    int skill_level;
    shared_data_t* shared;
} student_data_t;

void ms_sleep(unsigned int ms)
{
    struct timespec ts = {0, ms * 1000000};
    while (nanosleep(&ts, &ts));
}


void* teacher_work(void* arg)
{
    shared_data_t* sd = arg;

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
        int stop  = sd->time_over;
        pthread_mutex_unlock(&sd->mtx);

        ms_sleep(20);

        int passed;
        if (res >= 10) {
            printf("STUDENT <%d> FINISHED STAGE <%d>\n", sid, stage);
            passed = 1;
        } else {
            printf("STUDENT <%d> - YOU NEED TO FIX STAGE <%d>\n", sid, stage);
            passed = 0;
        }

        pthread_mutex_lock(&sd->mtx);
        sd->current_result = passed;

        if (stop && !sd->finished[sid]) {
            int grade = (res >= 10) ? 4 : (4 * res) / 20;
            sd->grades[sid] = grade;
            sd->finished[sid] = 1;
        }
        pthread_mutex_unlock(&sd->mtx);

        sem_post(&sd->sem_teacher);
    }

    printf("\nFINAL GRADES:\n");
    for (int i = 0; i < sd->n_students; i++)
        printf("STUDENT <%d>: %d\n", i, sd->grades[i]);

    return NULL;
}


void* student_work(void* arg)
{
    student_data_t* s = arg;
    shared_data_t* sd = s->shared;

    int stage = 1;
    
    while (stage <= 4) {
        pthread_mutex_lock(&sd->mtx);
        if (sd->time_over) {
            pthread_mutex_unlock(&sd->mtx);
            break;
        }
        pthread_mutex_unlock(&sd->mtx);

        int t = rand() % 401 + 100;
        ms_sleep(t);

        int q = rand() % 11;
        int result = q + s->skill_level;

        if (result >= 10) {
            printf("STUDENT <%d>: DONE STAGE <%d>\n", s->id, stage);
            stage++;
            continue;
        } else {
            printf("STUDENT <%d>: FAILED STAGE <%d>\n", s->id, stage);
        }

        sem_wait(&sd->sem_submit);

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

    sem_wait(&sd->sem_submit);

    pthread_mutex_lock(&sd->mtx);
    sd->current_student = s->id;
    sd->current_stage   = stage;
    sd->current_result  = s->skill_level;
    pthread_mutex_unlock(&sd->mtx);

    sem_post(&sd->sem_student);
    sem_wait(&sd->sem_teacher);

    sem_post(&sd->sem_submit);

    printf("STUDENT <%d>: I NAILED IT!\n", s->id);
    return NULL;
}


void alarm_handler(int sig)
{
    (void)sig;
}


int main(int argc, char** argv)
{
    if (argc != 2)
        ERR("Usage: ./a.out n (3<=n<=20)");

    int n = atoi(argv[1]);
    if (n < 3 || n > 20)
        ERR("Invalid n");

    srand(time(NULL));
    pthread_t teacher;
    pthread_t students[20];
    student_data_t data[20];
    shared_data_t sd;

    pthread_mutex_init(&sd.mtx, NULL);
    sem_init(&sd.sem_student, 0, 0);
    sem_init(&sd.sem_teacher, 0, 0);
    sem_init(&sd.sem_submit, 0, 1);

    sd.active = 1;
    sd.time_over = 0;
    sd.n_students = n;

    for (int i = 0; i < n; i++) {
        sd.finished[i] = 0;
        sd.grades[i] = 0;
    }

    struct sigaction sa = {0};
    sa.sa_handler = alarm_handler;
    sigaction(SIGALRM, &sa, NULL);

    alarm(3);

    pthread_create(&teacher, NULL, teacher_work, &sd);

    for (int i = 0; i < n; i++) {
        data[i].id = i;
        data[i].skill_level = rand() % 7 + 3;
        data[i].shared = &sd;
        pthread_create(&students[i], NULL, student_work, &data[i]);
    }

    pause();   // wait for alarm

    printf("\nEND OF TIME!\n");

    pthread_mutex_lock(&sd.mtx);
    sd.time_over = 1;
    pthread_mutex_unlock(&sd.mtx);

    for (int i = 0; i < n; i++)
        pthread_join(students[i], NULL);

    pthread_mutex_lock(&sd.mtx);
    sd.active = 0;
    pthread_mutex_unlock(&sd.mtx);

    sem_post(&sd.sem_student);
    pthread_join(teacher, NULL);

    pthread_mutex_destroy(&sd.mtx);
    sem_destroy(&sd.sem_student);
    sem_destroy(&sd.sem_teacher);
    sem_destroy(&sd.sem_submit);

    return 0;
}
