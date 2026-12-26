#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <libcc/rwbuf.h>
#include <libcc/WS.h>
#include <libcc/event.h>
#include <libcc/thread.h>

static struct {
    char path[_CC_MAX_PATH_];
    size_t length;
} root = {0};

/*
 * 1.
 * file size 8bit
 * file path name length 2bit
 * file path name (length char) /UUID/Documents/xxx.json
 * 
 * 2.
 * file context
 * 
 * 3.
 * file md5
*/
typedef struct _Sync_channel {
    uint64_t off;
    _cc_ws_header_t header;
    _cc_io_buffer_t *io;
    FILE *fp;
} _Sync_channel_t;

/**/
_CC_API_PRIVATE(_Sync_channel_t*) _Sync_alloc(_cc_socket_t fd) {
    _Sync_channel_t *channel = (_Sync_channel_t*)_cc_malloc(sizeof(_Sync_channel_t));

    channel->off = 0;
    channel->fp = NULL;
    channel->io = _cc_alloc_io_buffer(_CC_IO_BUFFER_SIZE_);
#if _SYNC_ENABLE_SSL_
    if (SYNC_SSL && channel->io) {
        channel->io->ssl = _SSL_accept(WS_SSL, fd);
    }
#endif
    return channel;
}

/**/
_CC_API_PRIVATE(void) _Sync_free(_Sync_channel_t *channel) {
    if (channel->io) {
        _cc_free_io_buffer(channel->io);
    }
    if (channel->fp) {
        fclose(channel->fp);
    }

    _cc_free(channel);
}

/**/
bool_t _Sync_heartbeat(_cc_event_t *e, byte_t oc) {
    _Sync_channel_t *channel = (_Sync_channel_t*)e->data;
    _cc_io_buffer_t *io = (_cc_io_buffer_t*)channel->io;
    byte_t buf[2];
    buf[0] = 0x80 | oc;
    buf[1] = 0;
    return (_cc_io_buffer_send(e, io, buf, 2) > 0);
}

int32_t _Sync_file(_Sync_channel_t *channel, const byte_t *bytes, int32_t length) {
    uint16_t name_length;
    int32_t off;
    char_t *name;
    char_t path[1024 * 4];
    const char_t relative_parent[4] = {'.','.',_CC_SLASH_C_,0};

    name_length = __r_i16(bytes);
    off = sizeof(uint16_t) + name_length;

    if (off > length) {
        return 0;
    }

    // read file name
    name = (char*)(bytes + sizeof(uint16_t));
    if (*name != _CC_SLASH_C_) {
        printf("path error.\n");
        return -1;
    }

    memcpy(path, root.path, root.length);
    memcpy(path + root.length - 1, name, name_length);
    path[root.length + name_length - 1] = 0;
    _cc_path_slashes(path + root.length);
    /*
    /opt/data/../../../usr/bin/
    Paths containing consecutive ../ traversal segments are considered invalid. 
    This prevents file upload operations from escaping the /opt/data/ sandbox and 
    writing to sensitive locations such as /usr/bin.
    */
    if (strstr(path + root.length, relative_parent) != NULL) {
        printf("Paths containing consecutive ../ traversal segments are considered invalid.\n");
        return -1;
    }
    _cc_mkdir(path, false);

    if (channel->fp) {
        fclose(channel->fp);
    }

    channel->fp = fopen(path, "wb");
    if (channel->fp == NULL) {
        printf("open file fail:%s\n", path);
        printf("error %s.\n", _cc_last_error(_cc_last_errno()));
        return -1;
    }
    return off;
}

/**/
bool_t _Sync_unpack(_cc_event_t *e) {
    _Sync_channel_t *channel = (_Sync_channel_t*)e->data;
    int32_t off = 0;
    _cc_io_buffer_t *io = (_cc_io_buffer_t*)channel->io;

    while (io->r.off > off) {
        if (channel->header.state == WS_DATA_OK || channel->header.state == WS_HEADER_PARTIAL) {
            off += _cc_ws_header_parser(&channel->header,io->r.bytes + off, io->r.off - off);
            if (channel->header.state == WS_HEADER_PARTIAL) {
                break;
            }
            //You can handle the packet
            switch (channel->header.operation) {
                case WS_OP_PING:
                case WS_OP_PONG:
                    if (channel->header.payload > (int64_t)io->r.limit) {
                        printf("big data fail. operation 0x%x\n", channel->header.operation);
                        return false;
                    }
                    break;
                case WS_OP_CONTINUATION:
                    printf("WS_OP_CONTINUATION operation 0x%x\n", channel->header.operation);
                    break;
                case WS_OP_TEXT:    //0x01
                case WS_OP_BINARY:  //0x02
                case WS_OP_JSON:    //0x03
                //case WS_OP_XML:   //0x04
                    break;
                case WS_OP_DISCONNECT:
                    return false;
                default:
                    /* not handled or failed */
                    printf("Unhandled ext operation 0x%x\n", channel->header.operation);
                    return false;
            }
        }

        switch (channel->header.operation) {
            case 0x01: { //header
                int32_t r = _Sync_file(channel, io->r.bytes + off, io->r.off - off);
                if (r == 0) {
                    goto DATA_PARTIAL;
                } else if (r < 0) {
                    return false;
                }
                off += r;
            }
            break;
            case 0x02: { // file
                int64_t remaining;
                int64_t length;
                if (channel->fp == NULL || channel->header.payload == 0) {
                    printf("fp == %ld || payload == %lld\n", (intptr_t)(channel->fp), channel->header.payload);
                    return false;
                }
                remaining = channel->header.payload - channel->off;
                length = io->r.off - off;
                if (remaining > length) {
                    fwrite(io->r.bytes + off, sizeof(byte_t), length, channel->fp);
                    channel->off += length;
                    off += length;
                } else {
                    fwrite(io->r.bytes + off, sizeof(byte_t), remaining, channel->fp);
                    channel->off += remaining;
                    off += remaining;
                }

                if (channel->header.payload == channel->off) {
                    channel->header.state = WS_DATA_OK;
                    fclose(channel->fp);
                    channel->fp = NULL;
                    printf("file recv done!\n");
                }
            }
            break;
            case 0x03://
                off += 16;
                printf("file md5 done!\n");
            break;
        }
    }

DATA_PARTIAL:
    if (off > 0) {
        io->r.off -= off;
        if (io->r.off > 0) {
            memmove(io->r.bytes, io->r.bytes + off, io->r.off);
        }
    }

    return true;
}

_CC_API_PRIVATE(bool_t) _Sync_handler(_cc_async_event_t *async, _cc_event_t *e, const uint32_t which) {
    _Sync_channel_t *channel = (_Sync_channel_t*)e->data;
    if (which & _CC_EVENT_ACCEPT_) {
        _cc_event_t *event;
        _cc_socket_t fd;
        _cc_async_event_t *async_event = _cc_get_async_event();
        struct sockaddr_storage remote_addr = {0};
        //struct sockaddr_in remote_addr = {0};
        _cc_socklen_t remote_addr_len = sizeof(struct sockaddr_storage);

        fd = async->accept(async, e, (_cc_sockaddr_t*)&remote_addr, &remote_addr_len);
        if (fd == _CC_INVALID_SOCKET_) {
            printf("accept fail %s.\n", _cc_last_error(_cc_last_errno()));
            return true;
        }

        _cc_set_socket_nonblock(fd, 1);

        event = _cc_alloc_event(async_event, _CC_EVENT_TIMEOUT_);
        if (event == NULL) {
            _cc_close_socket(fd);
            printf("accept alloc event fail.\n");
            return true;
        }

        event->fd = fd;
        event->callback = e->callback;
    #if _WS_ENABLE_SSL_
        event->timeout = 100; //wait SSL handshake complete
    #else
        event->timeout = e->timeout;
        _CC_SET_BIT(_CC_EVENT_READABLE_, event->flags);
    #endif

        channel = _Sync_alloc(fd);
        event->data = (uintptr_t)channel;

        if (async_event->attach(async_event, event) == false) {
            printf("thread %ld add socket (%d) event fial.\n", (intptr_t)_cc_get_thread_id(NULL), (int)fd);
            _cc_free_event(async_event, event);
            _Sync_free(channel);
            return true;
        }
/*
        if (remote_addr.ss_family == AF_INET) {
            struct sockaddr_in *a = (struct sockaddr_in *)&remote_addr;
            channel->remote.family = a->sin_family;
            _cc_inet_ntop(a->sin_family, &(a->sin_addr), channel->remote.address, _cc_countof(channel->remote.address));
        } else if (remote_addr.ss_family == AF_INET6) {
            struct sockaddr_in6 *a = (struct sockaddr_in6 *)&remote_addr;
            channel->remote.family = a->sin6_family;
            _cc_inet_ntop(a->sin6_family, &(a->sin6_addr), channel->remote.address, _cc_countof(channel->remote.address));
        }
*/  
        return true;
    } else if (which & _CC_EVENT_TIMEOUT_) {
#if _WS_ENABLE_SSL_
        _cc_io_buffer_t *io = (_cc_io_buffer_t*)channel->io;
        if (io && io->ssl && io->ssl->is_handshaked == false) {
            if (_SSL_do_handshake(io->ssl) == _CC_SSL_HS_ERROR_) {
                return false;
            }
            if (io->ssl->is_handshaked) {
                e->timeout = 60000;
                _CC_SET_BIT(_CC_EVENT_READABLE_, e->flags);
            }
            //wait SSL handshake complete
            return true;
        }
#endif
        printf("TCP timeout %d\n", e->fd);
        if (_Sync_heartbeat(e, WS_OP_PONG)) {
            return true;
        }

        return false;
    } else if (which & _CC_EVENT_CLOSED_) {
        printf("%d disconnect to client.\n", e->fd);
        if (e->data) {
            _Sync_free(channel);
            e->data = 0;
        }
        return false;
    }

    if (which & _CC_EVENT_READABLE_) {
        _cc_io_buffer_t *io = (_cc_io_buffer_t*)channel->io;
        do {
            int32_t off = _cc_io_buffer_read(e, io);
            if (off < 0) {
                //printf("read fail %s.", _cc_last_error(_cc_last_errno()));
                return false;
            } else if (off == 0) {
                break;
            }
            if (!_Sync_unpack(e)) {
                return false;
            }
        } while(true);
    }
 
    if (which & _CC_EVENT_WRITABLE_) {
        _cc_io_buffer_t *io = (_cc_io_buffer_t*)channel->io;
        if (io) {
            if (_cc_io_buffer_flush(e, io) < 0) {
                return false;
            }
        }

        if (_CC_ISSET_BIT(_CC_EVENT_WRITABLE_, e->flags)) {
            _CC_UNSET_BIT(_CC_EVENT_WRITABLE_, e->flags); 
        }
    }

    return true;
}

bool_t _WS_listener(uint16_t port) {
    struct sockaddr_in sa;
    _cc_async_event_t *async = _cc_get_async_event();
    _cc_event_t *event = _cc_alloc_event(async, _CC_EVENT_ACCEPT_);

    _cc_assert(async != NULL);
    _cc_assert(event != NULL);

    if (event == NULL) {
        return false;
    }

    event->timeout = 60000;
    event->callback = _Sync_handler;
    event->data = 0;

    _cc_inet_ipv4_addr(&sa, NULL, port);

    if (!_cc_tcp_listen(async, event, (_cc_sockaddr_t *)&sa, sizeof(struct sockaddr_in))) {
        _cc_free_event(async, event);
        _cc_assert(false);
        return false;
    }

    printf("listen:%d\n", port);
    return true;
}

int main(int argc, char *const argv[]) {
    int c;
    _cc_alloc_async_event(0, NULL);
    root.length = _cc_get_base_path(root.path, _cc_countof(root.path));

    _WS_listener(5500);

    while((c = getchar()) != 'q') {
        _cc_sleep(100);
    }
    _cc_free_async_event();
    return 0;
}