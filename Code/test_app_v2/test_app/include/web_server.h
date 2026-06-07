#ifndef WEB_SERVER_H
#define WEB_SERVER_H

#define WEB_PORT 80

/**
 * @brief Initialize the web server
 * @return Socket ID on success, -1 on failure
 */
int web_server_init();

/**
 * @brief Handle incoming web requests (non-blocking)
 * @param server_sock Socket ID
 */
void web_server_process(int server_sock);

#endif // WEB_SERVER_H
