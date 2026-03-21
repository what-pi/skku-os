#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int main() {
    int pid = fork();

    if (pid < 0) {
        printf("fork failed");
        exit(1);
    } else if (pid == 0) {
        printf("자식: 3초 뒤에 죽음\n");
        sleep(30);
        printf("자식: 종료!\n");
        exit(0);
    } else {
        printf("부모: 자식을 기다립니당\n", pid);
        int res = waitpid(pid);

        if (res == 0) {
            printf("부모: 부고장을 받았습니다\n");
        } else {
            printf("부모: 부고장을 받지 못했습니다.\n");
        }
    }

    exit(0);
}