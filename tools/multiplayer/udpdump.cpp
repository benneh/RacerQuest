// Listens for UDP datagrams on a port and prints them in hex: udpdump PORT SECONDS
#include <arpa/inet.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sys/socket.h>
#include <sys/time.h>
int main(int c, char **v) {
  int s = socket(AF_INET, SOCK_DGRAM, 0), on = 1;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
  sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(atoi(v[1]));
  if (bind(s, (sockaddr *)&a, sizeof a)) { perror("bind"); return 1; }
  timeval t{1, 0}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
  for (time_t end = time(nullptr) + atoi(v[2]); time(nullptr) < end;) {
    unsigned char b[4096]; sockaddr_in f{}; socklen_t l = sizeof f;
    ssize_t n = recvfrom(s, b, sizeof b, 0, (sockaddr *)&f, &l);
    if (n < 0) continue;
    printf("%s:%d %zd ", inet_ntoa(f.sin_addr), ntohs(f.sin_port), n);
    for (ssize_t i = 0; i < n; ++i) printf("%02x", b[i]);
    puts(""); fflush(stdout);
  }
}
