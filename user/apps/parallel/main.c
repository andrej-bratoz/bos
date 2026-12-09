// Processes and threads: `parallel` starts itself twice, and both copies print
// at the same time. Then four threads add up numbers together.
#include <bos.h>
#include <stdio.h>
#include <string.h>

static mutex_t lock = MUTEX_INIT;
static long total;              // shared by all threads, so protected by the lock

static int add_range(void* arg) {
    long first = (long)arg, sum = 0;
    for (long i = first; i < first + 1000; i++)
        sum += i;               // local: no lock needed
    mutex_lock(&lock);
    total += sum;
    mutex_unlock(&lock);
    return 0;
}

static int child(const char* name) {
    for (int i = 1; i <= 5; i++) {
        printf("%s (pid %d): %d\n", name, get_pid(), i);
        sleep_ms(200);
    }
    return 0;
}

int main(int argc, char** argv) {
    if (argc == 3 && strcmp(argv[1], "child") == 0)
        return child(argv[2]);

    char* first[]  = { argv[0], "child", "first", NULL };
    char* second[] = { argv[0], "child", "second", NULL };
    if (spawn("parallel.elf", first) < 0 || spawn("parallel.elf", second) < 0) {
        perror("spawn");
        return 1;
    }
    int pid, code;
    while ((pid = wait_process(-1, &code, -1)) > 0)
        printf("pid %d ended with code %d\n", pid, code);

    int threads[4];
    for (long i = 0; i < 4; i++)
        threads[i] = thread_create(add_range, (void*)(i * 1000));
    for (int i = 0; i < 4; i++)
        thread_join(threads[i], NULL);
    printf("sum of 0..3999 = %ld\n", total);
    return 0;
}
