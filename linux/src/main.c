#include <stdio.h>
#include <sys/utsname.h>
#include <unistd.h>

#define DEMS_VERSION "v0.1.0"

int main(void)
{
    struct utsname un;

    printf("================================\n");
    printf("    DEMS Device Manager\n");
    printf("    Version: %s\n", DEMS_VERSION);
    printf("================================\n");

    if (uname(&un) != 0) {
        perror("uname");
        return 1;
    }

    printf("[INFO] System: %s\n", un.sysname);
    printf("[INFO] Kernel: %s\n", un.release);
    printf("[INFO] Architecture: %s\n", un.machine);
    printf("[INFO] PID: %d\n", (int)getpid());
    printf("[INFO] System initialization successful\n");

    return 0;
}
