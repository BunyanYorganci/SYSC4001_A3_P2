/**
 * @file ta_marker_part2b_101216821.cpp
 * @author Bunyan Yorganci  101216821
 * @brief Assignment 3 Part 2 of SYSC4001
 * 
 */

#define _XOPEN_SOURCE 700

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <semaphore.h>

#define MAX_EXAMS    32
#define MAX_FILENAME 64

typedef struct {
    char rubric[5][32];
    char current_student[5];
    int  question_status[5];
    int  current_exam_index;
    int  total_exams;
    char exam_filenames[MAX_EXAMS][MAX_FILENAME];
    int  stop;
} SharedData;

sem_t *sem_rubric = NULL;
sem_t *sem_exam   = NULL;

static void random_sleep_range(int min_ms, int max_ms) {
    int range = max_ms - min_ms + 1;
    int ms = min_ms + (rand() % range);
    usleep(ms * 1000);
}

static void load_rubric_file(const char *rubric_path, SharedData *sh) {
    FILE *f = fopen(rubric_path, "r");
    if (!f) {
        perror("fopen rubric");
        exit(1);
    }

    char line[128];
    for (int i = 0; i < 5; i++) {
        if (!fgets(line, sizeof(line), f)) {
            fprintf(stderr, "Rubric file must have at least 5 lines\n");
            fclose(f);
            exit(1);
        }
        line[strcspn(line, "\r\n")] = '\0';
        strncpy(sh->rubric[i], line, sizeof(sh->rubric[i]) - 1);
        sh->rubric[i][sizeof(sh->rubric[i]) - 1] = '\0';
    }
    fclose(f);
}

static void save_rubric_file(const char *rubric_path, SharedData *sh) {
    FILE *f = fopen(rubric_path, "w");
    if (!f) {
        perror("fopen rubric for write");
        return;
    }
    for (int i = 0; i < 5; i++) {
        fprintf(f, "%s\n", sh->rubric[i]);
    }
    fclose(f);
}

static void load_exam_list(const char *exam_list_path, SharedData *sh) {
    FILE *f = fopen(exam_list_path, "r");
    if (!f) {
        perror("fopen exam list");
        exit(1);
    }

    char line[256];
    int count = 0;
    while (count < MAX_EXAMS && fgets(line, sizeof(line), f)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '\0') continue;
        strncpy(sh->exam_filenames[count], line, MAX_FILENAME - 1);
        sh->exam_filenames[count][MAX_FILENAME - 1] = '\0';
        count++;
    }
    fclose(f);

    if (count == 0) {
        fprintf(stderr, "Exam list file is empty\n");
        exit(1);
    }

    sh->total_exams = count;
    sh->current_exam_index = 0;
}

static void load_exam(SharedData *sh, int index) {
    if (index < 0 || index >= sh->total_exams) {
        sh->stop = 1;
        return;
    }

    const char *fname = sh->exam_filenames[index];
    FILE *f = fopen(fname, "r");
    if (!f) {
        perror("fopen exam file");
        sh->stop = 1;
        return;
    }

    char id[16];
    if (fscanf(f, "%4s", id) != 1) {
        fprintf(stderr, "Exam file %s must contain a 4-digit student number\n", fname);
        fclose(f);
        sh->stop = 1;
        return;
    }
    fclose(f);

    strncpy(sh->current_student, id, 4);
    sh->current_student[4] = '\0';

    for (int i = 0; i < 5; i++) {
        sh->question_status[i] = 0;
    }

    sh->current_exam_index = index;

    if (strcmp(sh->current_student, "9999") == 0) {
        sh->stop = 1;
    }
}

static void ta_process(int ta_id, SharedData *sh, const char *rubric_path) {
    srand((unsigned int)(time(NULL) ^ (getpid() << 16)));

    while (1) {
        sem_wait(sem_exam);
        int should_stop = sh->stop;
        int exam_idx = sh->current_exam_index;
        char student[5];
        strncpy(student, sh->current_student, 5);
        sem_post(sem_exam);

        if (should_stop) {
            printf("[TA %d] Stop flag set. Exiting.\n", ta_id);
            break;
        }

        printf("[TA %d] Starting work on exam index %d (student %s)\n",
               ta_id, exam_idx, student);

        for (int i = 0; i < 5; i++) {
            sem_wait(sem_rubric);
            printf("[TA %d] Reading rubric line %d: %s\n",
                   ta_id, i + 1, sh->rubric[i]);
            sem_post(sem_rubric);

            random_sleep_range(500, 1000);

            int change = rand() % 2;
            if (change) {
                sem_wait(sem_rubric);
                char *comma = strchr(sh->rubric[i], ',');
                if (comma && comma[1] != '\0') {
                    char old = comma[1];
                    comma[1] = (char)(comma[1] + 1);
                    printf("[TA %d] Corrected rubric line %d: %c -> %c (%s)\n",
                           ta_id, i + 1, old, comma[1], sh->rubric[i]);
                    save_rubric_file(rubric_path, sh);
                }
                sem_post(sem_rubric);
            }
        }

        int all_done;
        do {
            all_done = 1;

            for (int q = 0; q < 5; q++) {
                sem_wait(sem_exam);
                if (sh->stop) {
                    sem_post(sem_exam);
                    all_done = 1;
                    break;
                }
                if (sh->question_status[q] == 0) {
                    sh->question_status[q] = 1;
                    char stu[5];
                    strncpy(stu, sh->current_student, 5);
                    sem_post(sem_exam);

                    all_done = 0;
                    printf("[TA %d] Marking question %d for student %s\n",
                           ta_id, q + 1, stu);
                    random_sleep_range(1000, 2000);
                    printf("[TA %d] Finished question %d for student %s\n",
                           ta_id, q + 1, stu);
                } else {
                    sem_post(sem_exam);
                }
            }
        } while (!all_done);

        sem_wait(sem_exam);
        if (!sh->stop) {
            int next_index = sh->current_exam_index + 1;
            if (next_index >= sh->total_exams) {
                printf("[TA %d] No more exams. Setting stop flag.\n", ta_id);
                sh->stop = 1;
            } else {
                printf("[TA %d] Loading next exam index %d (%s)\n",
                       ta_id, next_index, sh->exam_filenames[next_index]);
                load_exam(sh, next_index);
            }
        }
        sem_post(sem_exam);
    }

    printf("[TA %d] Exiting.\n", ta_id);
}

int main(int argc, char *argv[]) {
    if (argc != 4) {
        fprintf(stderr,
                "Usage: %s <num_TAs> <rubric_file> <exam_list_file>\n",
                argv[0]);
        return 1;
    }

    int num_TAs = atoi(argv[1]);
    if (num_TAs < 2) {
        fprintf(stderr, "num_TAs must be >= 2\n");
        return 1;
    }

    const char *rubric_path = argv[2];
    const char *exam_list_path = argv[3];

    const char *shm_name      = "/ta_marker_shm_101216821_b";
    const char *sem_rubric_nm = "/sem_rubric_101216821";
    const char *sem_exam_nm   = "/sem_exam_101216821";

    int fd = shm_open(shm_name, O_CREAT | O_RDWR, 0666);
    if (fd == -1) {
        perror("shm_open");
        return 1;
    }

    if (ftruncate(fd, sizeof(SharedData)) == -1) {
        perror("ftruncate");
        return 1;
    }

    SharedData *sh = static_cast<SharedData*>(
      mmap(NULL, sizeof(SharedData),
        PROT_READ | PROT_WRITE,
        MAP_SHARED,
        fd, 0)
    );

    memset(sh, 0, sizeof(*sh));

    load_rubric_file(rubric_path, sh);
    load_exam_list(exam_list_path, sh);
    load_exam(sh, 0);

    printf("[PARENT] Loaded first exam index 0 (student %s)\n",
           sh->current_student);

    sem_rubric = sem_open(sem_rubric_nm, O_CREAT, 0666, 1);
    if (sem_rubric == SEM_FAILED) {
        perror("sem_open rubric");
        return 1;
    }

    sem_exam = sem_open(sem_exam_nm, O_CREAT, 0666, 1);
    if (sem_exam == SEM_FAILED) {
        perror("sem_open exam");
        return 1;
    }

    for (int i = 0; i < num_TAs; i++) {
        pid_t pid = fork();
        if (pid < 0) {
            perror("fork");
            sh->stop = 1;
        } else if (pid == 0) {
            ta_process(i + 1, sh, rubric_path);
            munmap(sh, sizeof(*sh));
            close(fd);
            sem_close(sem_rubric);
            sem_close(sem_exam);
            exit(0);
        }
    }

    for (int i = 0; i < num_TAs; i++) {
        wait(NULL);
    }

    printf("[PARENT] All TAs finished. Cleaning up.\n");

    munmap(sh, sizeof(*sh));
    close(fd);
    shm_unlink(shm_name);

    sem_close(sem_rubric);
    sem_close(sem_exam);
    sem_unlink(sem_rubric_nm);
    sem_unlink(sem_exam_nm);

    return 0;
}
