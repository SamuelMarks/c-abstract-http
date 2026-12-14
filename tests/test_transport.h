
#ifndef TEST_TRANSPORT_H
#define TEST_TRANSPORT_H

#ifdef __cplusplus
extern "C" {
#endif /* __cplusplus */

/* clang-format off */
#include "greatest.h"
#include <c_abstract_http/http_types.h>
#include <c_abstract_http/transport.h>
#include "mock_alloc.h"
/* clang-format on */

TEST test_transport_global(void) {
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, transport_global_init());
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, transport_global_cleanup());
  PASS();
}

TEST test_transport_factory(void) {
  struct HttpClient client = {0};

  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, transport_factory_init_client(NULL));

  client.thread_pool = (struct AbstractHttpThreadPool *)(size_t)0x1234;
  client.loop = (struct ModalityEventLoop *)(size_t)0x5678;
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, transport_factory_init_client(&client));
  ASSERT(client.send != NULL);
  ASSERT(client.send_multi != NULL);
  ASSERT_EQ((struct AbstractHttpThreadPool *)(size_t)0x1234,
            client.thread_pool);
  ASSERT_EQ((struct ModalityEventLoop *)(size_t)0x5678, client.loop);
  client.thread_pool = NULL;
  client.loop = NULL;

  /* Double init must be rejected without leaking existing transport context */
  ASSERT_EQ(C_ABSTRACT_HTTP_ERR_INVAL, transport_factory_init_client(&client));

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, transport_factory_cleanup_client(NULL));
#if defined(C_ABSTRACT_HTTP_USE_APPLE)
  {
    c_abstract_http_error_t rc_tmp;
    g_mock_config_free_fail = 1;
    rc_tmp = transport_factory_cleanup_client(&client);
    g_mock_config_free_fail = 0;
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_IO, rc_tmp);
  }
#endif
  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS, transport_factory_cleanup_client(&client));
  ASSERT(client.transport == NULL);
  ASSERT(client.send == NULL);
  ASSERT(client.send_multi == NULL);

  ASSERT_EQ(C_ABSTRACT_HTTP_SUCCESS,
            transport_factory_cleanup_client(
                &client)); /* test client->transport == NULL case */

#if defined(C_ABSTRACT_HTTP_TEST_OOM)
  g_mock_alloc_count = 0;
  g_mock_alloc_fail = 1;
  {
    c_abstract_http_error_t rc = transport_factory_init_client(&client);
#if defined(_WIN32)
    if (rc != C_ABSTRACT_HTTP_ERR_IO && rc != C_ABSTRACT_HTTP_ERR_NOTSUP) {
      ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
    }
#else
    ASSERT_EQ(C_ABSTRACT_HTTP_ERR_NOMEM, rc);
#endif
  }
  g_mock_alloc_fail = 0;
#endif

  PASS();
}

SUITE(transport_suite) {
  RUN_TEST(test_transport_global);
  RUN_TEST(test_transport_factory);
}

#ifdef __cplusplus
}
#endif /* __cplusplus */
#endif /* TEST_TRANSPORT_H */
