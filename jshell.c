#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <signal.h>
#include <dirent.h>
#include <fcntl.h>

#define MAX_CMD_LEN 1024
#define MAX_ARGS 64
#define HISTORY_MAX 1000
#define HISTORY_FILE ".jshell_history"

// Global History Variables
char *history[HISTORY_MAX];
int history_count = 0;

// --- Function Prototypes ---
void setup_signals();
void sigchld_handler(int signo);
void handle_sigint(int signo);
void handle_sigtstp(int signo);

void load_history();
void save_history();
void add_history(const char *cmd);

char **parse_command(char *line, int *is_bg);
int execute_builtin(char **args);
void execute_external(char **args, int is_bg);

// Custom Built-in Implementations
void builtin_ls();
void builtin_cd(char **args);
void builtin_pwd();
void builtin_history();

// --- Main Shell Loop ---
int main() {
    char *line = NULL;
    size_t len = 0;
    ssize_t read;
    int is_bg = 0;

    setup_signals();
    load_history();

    while (1) {
        printf("JSHELL> ");
        fflush(stdout);

        // Read input; Ctrl+D triggers EOF (read == -1)
        read = getline(&line, &len, stdin);
        
        if (read == -1) {
            printf("\n[JSHELL] Exiting... (Ctrl+D detected)\n");
            break;
        }

        // Remove newline character
        if (line[read - 1] == '\n') {
            line[read - 1] = '\0';
        }

        if (strlen(line) == 0) continue;

        add_history(line);

        // Parse and Execute
        char **args = parse_command(line, &is_bg);
        
        if (args[0] != NULL) {
            if (!execute_builtin(args)) {
                execute_external(args, is_bg);
            }
        }
        
        free(args);
    }

    save_history();
    free(line);
    return 0;
}

// --- Signal Management ---
void setup_signals() {
    // Reap background processes automatically to prevent zombies
    struct sigaction sa_chld;
    sigemptyset(&sa_chld.sa_mask);
    sa_chld.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    sa_chld.sa_handler = sigchld_handler;
    sigaction(SIGCHLD, &sa_chld, NULL);

    // Override Ctrl+C and Ctrl+Z in the main shell
    signal(SIGINT, handle_sigint);
    signal(SIGTSTP, handle_sigtstp);
}

void sigchld_handler(int signo) {
    // WNOHANG ensures the shell doesn't block waiting
    while (waitpid(-1, NULL, WNOHANG) > 0);
}

void handle_sigint(int signo) {
    printf("\nJSHELL> ");
    fflush(stdout);
}

void handle_sigtstp(int signo) {
    printf("\nJSHELL> ");
    fflush(stdout);
}

// --- History Management ---
void load_history() {
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s", getenv("HOME"), HISTORY_FILE);
    FILE *f = fopen(path, "r");
    if (!f) return;

    char line[MAX_CMD_LEN];
    while (fgets(line, sizeof(line), f) && history_count < HISTORY_MAX) {
        line[strcspn(line, "\n")] = 0; // strip newline
        history[history_count++] = strdup(line);
    }
    fclose(f);
}

void save_history() {
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s", getenv("HOME"), HISTORY_FILE);
    FILE *f = fopen(path, "w");
    if (!f) return;

    for (int i = 0; i < history_count; i++) {
        fprintf(f, "%s\n", history[i]);
        free(history[i]); // Clean up memory while we're at it
    }
    fclose(f);
}

void add_history(const char *cmd) {
    if (history_count < HISTORY_MAX) {
        history[history_count++] = strdup(cmd);
    } else {
        free(history[0]);
        for (int i = 1; i < HISTORY_MAX; i++) {
            history[i - 1] = history[i];
        }
        history[HISTORY_MAX - 1] = strdup(cmd);
    }
}

// --- Parsing ---
char **parse_command(char *line, int *is_bg) {
    int bufsize = MAX_ARGS;
    int position = 0;
    char **tokens = malloc(bufsize * sizeof(char*));
    char *token;

    *is_bg = 0;
    token = strtok(line, " \t\r\n\a");
    while (token != NULL) {
        if (strcmp(token, "&") == 0) {
            *is_bg = 1; // Mark as background process
        } else {
            tokens[position++] = token;
        }
        token = strtok(NULL, " \t\r\n\a");
    }
    tokens[position] = NULL;
    return tokens;
}

// --- Built-in Commands ---
int execute_builtin(char **args) {
    if (strcmp(args[0], "exit") == 0) {
        save_history();
        printf("[JSHELL] Exiting...\n");
        exit(0);
    } else if (strcmp(args[0], "cd") == 0) {
        builtin_cd(args);
        return 1;
    } else if (strcmp(args[0], "pwd") == 0) {
        builtin_pwd();
        return 1;
    } else if (strcmp(args[0], "ls") == 0) {
        builtin_ls();
        return 1;
    } else if (strcmp(args[0], "history") == 0) {
        builtin_history();
        return 1;
    }
    return 0; // Not a built-in
}

void builtin_cd(char **args) {
    if (args[1] == NULL) {
        chdir(getenv("HOME"));
    } else {
        if (chdir(args[1]) != 0) {
            perror("JSHELL: cd");
        }
    }
}

void builtin_pwd() {
    char cwd[1024];
    if (getcwd(cwd, sizeof(cwd)) != NULL) {
        printf("%s\n", cwd);
    } else {
        perror("JSHELL: pwd");
    }
}

void builtin_ls() {
    struct dirent *d;
    DIR *dh = opendir(".");
    if (!dh) {
        perror("JSHELL: ls");
        return;
    }
    while ((d = readdir(dh)) != NULL) {
        if (d->d_name[0] == '.') continue; // Skip hidden files
        printf("%s  ", d->d_name);
    }
    printf("\n");
    closedir(dh);
}

void builtin_history() {
    for (int i = 0; i < history_count; i++) {
        printf("%d %s\n", i + 1, history[i]);
    }
}

// --- External Command Execution ---
void execute_external(char **args, int is_bg) {
    pid_t pid = fork();

    if (pid == 0) {
        // Child Process
        
        // Restore default signal handling so commands like 'sleep' can be interrupted
        signal(SIGINT, SIG_DFL);
        signal(SIGTSTP, SIG_DFL);

        if (execvp(args[0], args) == -1) {
            perror("JSHELL");
        }
        exit(EXIT_FAILURE);
    } else if (pid < 0) {
        // Fork failed
        perror("JSHELL: fork");
    } else {
        // Parent Process
        if (!is_bg) {
            // Foreground process: wait for it to finish
            int status;
            waitpid(pid, &status, WUNTRACED);
        } else {
            // Background process
            printf("[JSHELL] Process started in background with PID: %d\n", pid);
        }
    }
}

