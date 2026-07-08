// Unstick a Sensel Morph left streaming by a killed process: blindly write
// SCAN_ENABLED = 0, then drain the stale frame backlog so the next open's
// magic-register probe sees a clean line.
//
//   cc -O2 -o morph_unstick morph_unstick.c && ./morph_unstick /dev/cu.usbmodemXXXX
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
#include <sys/time.h>

static void drainFor(int fd, int ms) {
    unsigned char junk[4096];
    struct timeval t0, t;
    gettimeofday(&t0, NULL);
    long total = 0;
    for (;;) {
        long got = read(fd, junk, sizeof junk);
        if (got > 0) total += got;
        gettimeofday(&t, NULL);
        long el = (t.tv_sec - t0.tv_sec) * 1000 + (t.tv_usec - t0.tv_usec) / 1000;
        if (el > ms) break;
        usleep(5000);
    }
    printf("  drained %ld stale bytes\n", total);
}

int main(int argc, char** argv) {
    const char* port = argc > 1 ? argv[1] : "/dev/cu.usbmodem2050B24B4D341";
    int fd = open(port, O_RDWR | O_NONBLOCK | O_NOCTTY);
    if (fd < 0) { perror("open"); return 1; }

    struct termios opt;
    tcgetattr(fd, &opt);
    opt.c_iflag &= ~(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON);
    opt.c_oflag &= ~OPOST;
    opt.c_lflag &= ~(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
    opt.c_cflag &= ~(CSIZE | PARENB);
    opt.c_cflag |= CS8;
    cfsetispeed(&opt, B115200);
    cfsetospeed(&opt, B115200);
    tcsetattr(fd, TCSANOW, &opt);

    // write SCAN_ENABLED (0x25) = 0: header {addr, reg, size} + data + checksum
    unsigned char stop[] = { 0x01, 0x25, 0x01, 0x00, 0x00 };
    if (write(fd, stop, sizeof stop) != (long)sizeof stop) { perror("write"); return 1; }
    printf("sent SCAN_ENABLED=0 to %s\n", port);
    drainFor(fd, 600);

    close(fd);
    printf("done. the Morph should now answer a normal open.\n");
    return 0;
}
