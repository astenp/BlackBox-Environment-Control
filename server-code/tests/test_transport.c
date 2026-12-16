#include "darkbox/transport.h"
#include <assert.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>

static void init_transport(darkbox_transport *transport, int fd)
{ memset(transport, 0, sizeof(*transport)); transport->file_descriptor = fd; }

int main(void)
{
    int pipe_fds[2]; darkbox_transport transport; char line[DARKBOX_TRANSPORT_MAX_MESSAGE + 1];
    assert(pipe(pipe_fds) == 0); init_transport(&transport, pipe_fds[0]);
    assert(write(pipe_fds[1], "{\"a\":1", strlen("{\"a\":1")) == (ssize_t)strlen("{\"a\":1"));
    assert(write(pipe_fds[1], "}\n{\"b\":2}\n", strlen("}\n{\"b\":2}\n")) == (ssize_t)strlen("}\n{\"b\":2}\n"));
    close(pipe_fds[1]);
    assert(darkbox_transport_read_line(&transport, line, sizeof(line)) == 1);
    assert(strcmp(line, "{\"a\":1}") == 0);
    assert(darkbox_transport_read_line(&transport, line, sizeof(line)) == 1);
    assert(strcmp(line, "{\"b\":2}") == 0);
    assert(darkbox_transport_read_line(&transport, line, sizeof(line)) == 0);
    close(pipe_fds[0]);

    memset(&transport, 0, sizeof(transport));
    assert(darkbox_transport_feed(&transport, "{\"partial\":", strlen("{\"partial\":"), line, sizeof(line)) == 0);
    assert(darkbox_transport_feed(&transport, "true}\n", strlen("true}\n"), line, sizeof(line)) == 1);
    assert(strcmp(line, "{\"partial\":true}") == 0);
    assert(darkbox_transport_feed(&transport, "\n", 1, line, sizeof(line)) == -3);

    memset(&transport, 0, sizeof(transport));
    { char oversized[DARKBOX_TRANSPORT_MAX_MESSAGE + 2]; memset(oversized, 'x', sizeof(oversized)); oversized[sizeof(oversized) - 1] = '\n';
      assert(darkbox_transport_feed(&transport, oversized, sizeof(oversized), line, sizeof(line)) == -2); }
    return 0;
}
