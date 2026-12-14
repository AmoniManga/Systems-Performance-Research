#include "smallsh.h"

#define MAXJOBS 32
#define RUNNING 1
#define STOPPED 2

struct job {
    int id;
    pid_t pid;
    pid_t pgid;
    int state;
    char cmd[MAXBUF];
};

static struct job jobs[MAXJOBS];
static int next_job_id = 1;

static char inpbuf[MAXBUF], tokbuf[2 * MAXBUF], *ptr = inpbuf, *tok = tokbuf;
static char special[] = {' ', '\t', '&', ';', '\n', '\0'};
static char *prompt = "Command> ";

int inarg(char c) {
    char *wrk;
    for (wrk = special; *wrk; wr++) {
        if (c == *wrk) {
            return 0;
        }
    }
    return 1;
}

int userin(char *p) {
    int c, count;
    ptr = inpbuf;
    tok = tokbuf;

    printf("%s", p);
    fflush(stdout);
    count = 0;

    while (1) {
        if ((c = getchar()) == EOF) {
            return EOF;
        }
        if (count < MAXBUF) {
            inpbuf[count++] = (char)c;
        }
        if (c == '\n' && count < MAXBUF) {
            inpbuf[count] = '\0';
            return count;
        }
        if (c == '\n') {
            printf("smallsh: input line too long\n");
            count = 0;
            printf("%s", p);
            fflush(stdout);
        }
    }
}

int gettok(char **outptr) {
    int type;
    *outptr = tok;

    while (*ptr == ' ' || *ptr == '\t') {
        ptr++;
    }

    *tok++ = *ptr;

    switch (*ptr++) {
        case '\n':
            type = EOL;
            break;
        case '&':
            type = AMPERSAND;
            break;
        case ';':
            type = SEMICOLON;
            break;
        default:
            type = ARG;
            while (inarg(*ptr)) {
                *tok++ = *ptr++;
            }
    }

    *tok++ = '\0';
    return type;
}

void add_job(pid_t pid, pid_t pgid, int state, char **cline) {
    for (int i = 0; i < MAXJOBS; i++) {
        if (jobs[i].pid == 0) {
            jobs[i].id = next_job_id++;
            jobs[i].pid = pid;
            jobs[i].pgid = pgid;
            jobs[i].state = state;
            jobs[i].cmd[0] = '\0';
            for (int j = 0; cline[j] != NULL; j++) {
                if (j > 0) {
                    strncat(jobs[i].cmd, " ", MAXBUF - strlen(jobs[i].cmd) - 1);
                }
                strncat(jobs[i].cmd, cline[j], MAXBUF - strlen(jobs[i].cmd) - 1);
            }
            return;
        }
    }
}

void remove_job(pid_t pid) {
    for (int i = 0; i < MAXJOBS; i++) {
        if (jobs[i].pid == pid) {
            jobs[i].pid = 0;
            jobs[i].pgid = 0;
            jobs[i].state = 0;
            jobs[i].cmd[0] = '\0';
            return;
        }
    }
}

struct job *find_job(char *arg) {
    if (arg == NULL) {
        return NULL;
    }
    if (arg[0] == '%') {
        int id = atoi(arg + 1);
        for (int i = 0; i < MAXJOBS; i++) {
            if (jobs[i].pid != 0 && jobs[i].id == id) {
                return &jobs[i];
            }
        }
    } else {
        pid_t pid = (pid_t)atoi(arg);
        for (int i = 0; i < MAXJOBS; i++) {
            if (jobs[i].pid != 0 && jobs[i].pid == pid) {
                return &jobs[i];
            }
        }
    }
    return NULL;
}

void check_jobs(void) {
    int status;
    pid_t pid;

    while ((pid = waitpid(-1, &status, WNOHANG | WUNTRACED)) > 0) {
        if (WIFEXITED(status) || WIFSIGNALED(status)) {
            for (int i = 0; i < MAXJOBS; i++) {
                if (jobs[i].pid == pid) {
                    printf("[%d] Done\t%s\n", jobs[i].id, jobs[i].cmd);
                    remove_job(pid);
                    break;
                }
            }
        } else if (WIFSTOPPED(status)) {
            for (int i = 0; i < MAXJOBS; i++) {
                if (jobs[i].pid == pid) {
                    jobs[i].state = STOPPED;
                    printf("\n[%d] Stopped\t%s\n", jobs[i].id, jobs[i].cmd);
                    break;
                }
            }
        }
    }
}

void wait_fg(pid_t pid, char **cline) {
    int status;
    pid_t shell_pgid = getpgrp();

    if (tcsetpgrp(STDIN_FILENO, pid) < 0) {
    }

    if (waitpid(pid, &status, WUNTRACED) > 0) {
        if (WIFSTOPPED(status)) {
            int found = 0;
            for (int i = 0; i < MAXJOBS; i++) {
                if (jobs[i].pid == pid) {
                    jobs[i].state = STOPPED;
                    printf("\n[%d] Stopped\t%s\n", jobs[i].id, jobs[i].cmd);
                    found = 1;
                    break;
                }
            }
            if (!found) {
                add_job(pid, pid, STOPPED, cline);
                for (int i = 0; i < MAXJOBS; i++) {
                    if (jobs[i].pid == pid) {
                        printf("\n[%d] Stopped\t%s\n", jobs[i].id, jobs[i].cmd);
                        break;
                    }
                }
            }
        } else {
            remove_job(pid);
            if (WIFSIGNALED(status)) {
                printf("\n");
            }
        }
    }

    if (tcsetpgrp(STDIN_FILENO, shell_pgid) < 0) {
    }
}

int run_builtin(char **cline) {
    if (strcmp(cline[0], "exit") == 0) {
        exit(0);
    }

    if (strcmp(cline[0], "cd") == 0) {
        char *dir = cline[1] ? cline[1] : getenv("HOME");
        if (dir != NULL && chdir(dir) < 0) {
            perror("cd");
        }
        return 1;
    }

    if (strcmp(cline[0], "jobs") == 0) {
        for (int i = 0; i < MAXJOBS; i++) {
            if (jobs[i].pid != 0) {
                printf("[%d] %d (%s)\t%s\n", jobs[i].id, (int)jobs[i].pid,
                       jobs[i].state == RUNNING ? "Running" : "Stopped", jobs[i].cmd);
            }
        }
        return 1;
    }

    if (strcmp(cline[0], "fg") == 0) {
        struct job *j = find_job(cline[1]);
        if (j == NULL) {
            fprintf(stderr, "fg: job not found\n");
            return 1;
        }
        j->state = RUNNING;
        printf("%s\n", j->cmd);
        kill(-j->pgid, SIGCONT);
        char *dummy[2] = {j->cmd, NULL};
        wait_fg(j->pid, dummy);
        return 1;
    }

    if (strcmp(cline[0], "bg") == 0) {
        struct job *j = find_job(cline[1]);
        if (j == NULL) {
            fprintf(stderr, "bg: job not found\n");
            return 1;
        }
        j->state = RUNNING;
        printf("[%d] %s &\n", j->id, j->cmd);
        kill(-j->pgid, SIGCONT);
        return 1;
    }

    if (strcmp(cline[0], "kill") == 0) {
        int sig = SIGTERM;
        char *target = cline[1];
        if (cline[1] != NULL && cline[1][0] == '-') {
            sig = atoi(cline[1] + 1);
            target = cline[2];
        }
        struct job *j = find_job(target);
        if (j != NULL) {
            if (kill(-j->pgid, sig) < 0) {
                perror("kill");
            }
        } else if (target != NULL) {
            pid_t pid = (pid_t)atoi(target);
            if (pid > 0) {
                if (kill(pid, sig) < 0) {
                    perror("kill");
                }
            } else {
                fprintf(stderr, "kill: invalid target\n");
            }
        } else {
            fprintf(stderr, "Usage: kill [-sig] <%%job|pid>\n");
        }
        return 1;
    }

    return 0;
}

int runcommand(char **cline, int where) {
    pid_t pid;

    if (run_builtin(cline)) {
        return 0;
    }

    pid = fork();
    if (pid < 0) {
        perror("smallsh");
        return -1;
    }

    if (pid == 0) {
        setpgid(0, 0);
        if (where == FOREGROUND) {
            if (tcsetpgrp(STDIN_FILENO, getpid()) < 0) {
            }
        }
        signal(SIGINT, SIG_DFL);
        signal(SIGTSTP, SIG_DFL);
        signal(SIGTTIN, SIG_DFL);
        signal(SIGTTOU, SIG_DFL);

        execvp(*cline, cline);
        perror(*cline);
        exit(1);
    }

    setpgid(pid, pid);

    if (where == BACKGROUND) {
        add_job(pid, pid, RUNNING, cline);
        for (int i = 0; i < MAXJOBS; i++) {
            if (jobs[i].pid == pid) {
                printf("[%d] %d\n", jobs[i].id, (int)pid);
                break;
            }
        }
        return 0;
    }

    wait_fg(pid, cline);
    return 0;
}

void procline(void) {
    char *arg[MAXARG + 1];
    int toktype;
    int narg;
    int type;

    narg = 0;

    while (1) {
        toktype = gettok(&arg[narg]);
        switch (toktype) {
            case ARG:
                if (narg < MAXARG) {
                    narg++;
                }
                break;
            case EOL:
            case SEMICOLON:
            case AMPERSAND:
                if (toktype == AMPERSAND) {
                    type = BACKGROUND;
                } else {
                    type = FOREGROUND;
                }
                if (narg != 0) {
                    arg[narg] = NULL;
                    runcommand(arg, type);
                }
                if (toktype == EOL) {
                    return;
                }
                narg = 0;
                break;
        }
    }
}

int main(void) {
    signal(SIGINT, SIG_IGN);
    signal(SIGTSTP, SIG_IGN);
    signal(SIGTTIN, SIG_IGN);
    signal(SIGTTOU, SIG_IGN);

    setpgid(0, 0);
    if (tcsetpgrp(STDIN_FILENO, getpgrp()) < 0) {
    }

    while (1) {
        check_jobs();
        if (userin(prompt) == EOF) {
            break;
        }
        procline();
    }

    printf("\n");
    return 0;
}