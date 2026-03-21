#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int main() {
    int pid = fork();

    if (pid < 0) {
        printf("fork failed");
        exit(1);
    } else if (pid == 0) {
        printf("Child: I will die in 3 seconds.. \n");
        pause(30);
        printf("Child: EXIT!\n");
        exit(0);
    } else {
        printf("Parent: Waiting for child(pid: %d)\n", pid);
        int res = waitpid(pid);

        if (res == 0) {
            printf("Parent: I received death notice\n");
        } else {
          printf("Parent: I didn't received death notice\n");
        }
    }

    exit(0);
}