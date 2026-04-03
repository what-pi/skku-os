#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int main() {
    int pid = fork();
    int pid2 = fork();
    int pid3 = fork();

    (void)pid2;
    (void)pid3;

    if (pid < 0) {
        printf("fork failed");
        exit(1);
    } else if (pid == 0) {
        printf("Child: I will die in 3 seconds.. \n");
        printf("child: getnice\n");
        printf("child: nice: %d\n", getnice(getpid()));

        pause(30);
        for(;;);
    } else {
        pause(2); 
        printf("Parent: Waiting for child(pid: %d)\n", pid);
        int res = waitpid(pid);

        if (res == 0) {
            printf("Parent: I received death notice\n");
        } else {
          printf("Parent: I didn't received death notice\n");
        }
            pid = getpid();

            printf("ps\n");
            ps(0);
            ps(pid);

            printf("meminfo\n");
            meminfo();

            printf("getnice\n");
            printf("nice: %d\n", getnice(pid));

            printf("setnice 10 \n");
            setnice(3, 10);

            printf("getnice\n");
            printf("nice: %d\n", getnice(pid));

            printf("setnice -1\n");
            setnice(3, -1);

            printf("getnice\n");
            printf("nice: %d\n", getnice(pid));

            ps(0); 
            exit(0);
    }

}
