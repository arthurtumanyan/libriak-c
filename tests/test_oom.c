/*
 File:   test_oom.c
 SPDX-License-Identifier: GPL-3.0-or-later

 Allocation failures inside the library, against the in-process stub of
 stub_pb.h. The library objects are linked with malloc() wrapped, so that
 one allocation of a chosen size fails.
 */

#include <stdio.h>
#include <stdlib.h>

#include "check.h"
#include "riak/riak.h"
#include "stub_pb.h"

void *__real_malloc(size_t size);
void *__wrap_malloc(size_t size);

/* the next malloc() of this size returns NULL */
static atomic_size_t fail_size;

void *__wrap_malloc(size_t size) {
    size_t want = size;
    if (size != 0 && atomic_compare_exchange_strong(&fail_size, &want, 0)) {
        return NULL;
    }
    return __real_malloc(size);
}

/* A kept connection that the server closed is freed before a new one is
 * opened; when the new one cannot be allocated, the next request opens it
 * again. */
static void test_reopen_fails(void) {
    riak_config cfg;
    riak_config_init(&cfg);
    cfg.port = stub_start();
    cfg.max_retries = 0;
    riak_client *c = NULL;
    CHECK_EQ_INT(riak_client_new(&cfg, &c), RIAK_OK);
    riak_object o;
    CHECK_EQ_INT(riak_get(c, "b", "bye", NULL, &o), RIAK_E_NOT_FOUND);
    stub_sleep_ms(100); /* the close reaches the client */
    /* RBUF_SIZE of src/pbconn.c: the receive buffer of the new connection */
    atomic_store(&fail_size, 16384);
    CHECK_EQ_INT(riak_ping(c), RIAK_E_NOMEM);
    CHECK_EQ_INT(riak_ping(c), RIAK_OK);
    riak_client_free(c);
}

int main(void) {
    (void)stub_start_tls; /* TLS is covered by test_pb */
    CHECK_EQ_INT(riak_global_init(), RIAK_OK);
    RUN(test_reopen_fails);
    riak_global_cleanup();
    return CHECK_DONE();
}
