#include <stdio.h>
#include <locale.h>
#include <sys/stat.h>
#include <libcc/rwbuf.h>
#include <libcc/WS.h>
#include <libcc/event.h>

static int quit = 0;
//A simple example program which connects to a server


static FILE *fp = NULL;
static const struct {
    char *file;
    size_t length;
} upload_file = {_CC_STRING("/libcc.txt")};

/*
 * 1.
 * file path name length 2bit
 * file path name (length char) /UUID/Documents/xxx.json
 * 
 * 2.
 * file context
 * 
 * 3.
 * file md5 16bit
*/

uint64_t get_file_payload_fp(FILE *fp) {
    int fd = fileno(fp);
    struct stat st;
    if (fstat(fd, &st) != 0) {
        return 0;
    }
    return (uint64_t)st.st_size;
}

void send_io_file(_cc_io_buffer_t *io) {
    uint64_t length = get_file_payload_fp(fp);
    //第一个包
    io->w.off = _cc_ws_header(io->w.bytes, 0x01, sizeof(uint16_t) + upload_file.length, NULL);
    io->w.off += __w_i16(io->w.bytes + io->w.off, (uint16_t)upload_file.length);
    memcpy(io->w.bytes + io->w.off, upload_file.file, upload_file.length);
    io->w.off += upload_file.length;
    //第二个包头部
    io->w.off += _cc_ws_header(io->w.bytes + io->w.off, 0x02, length, NULL);
}

void send_io_file_finish(_cc_io_buffer_t *io) {
    io->w.off += _cc_ws_header(io->w.bytes + io->w.off, 0x03, 16, NULL);
    memset(io->w.bytes + io->w.off, 0, 16);
    io->w.off += 16;
}

/**
 * 非阻塞文件发送处理器
 * @param fp 文件句柄
 * @param e 事件对象，包含 socket fd 和 io buffer
 * @return 
 *  true: 继续传输（文件未读完或缓冲区仍有数据）
 *  false: 发生错误
 */
bool_t handle_file_send(_cc_event_t *e) {
    _cc_io_buffer_t *io = (_cc_io_buffer_t *)e->data;
    int32_t off = 0;
    if (io->w.off > 0) {
        off = _cc_send(e->fd, io->w.bytes, io->w.off);
        if (off < 0) {
            // 真实错误（连接断开等）这里不关闭fp 在销毁io 时判断fp 再关闭
            return false;
        } else if (off == 0) {
            return true;
        } else if (off < io->w.off) {
            // 移动未发送的数据到缓冲区头部
            memmove(io->w.bytes, io->w.bytes + off, io->w.off - off);
            io->w.off -= off;
            // 缓冲区仍有数据，但 socket 可能又满了，或者我们想先读新数据？
            // 通常策略：如果缓冲区还有空间，继续读；如果没空间，等待下次可写
            // 这里为了简单，返回 true，让外层决定是继续读还是等待
            return true;
        } else {
            // 全部发送完毕
            io->w.off = 0;
            //文件发送完毕
            if (fp == NULL) {
                // 缓冲区也空了，传输彻底完成
                _CC_UNSET_BIT(_CC_EVENT_WRITABLE_, e->flags);
                printf("%.*s send done!\n", (int)upload_file.length, upload_file.file);
            }
        }
    }

    // --- 第二阶段：如果缓冲区有空闲，从文件读取新数据 ---
    if (fp && io->w.off < io->w.limit) {
        // 从文件读取数据追加到缓冲区末尾
        off = fread(io->w.bytes + io->w.off, 1, io->w.limit - io->w.off, fp);
        if (off > 0) {
            io->w.off += off;
            // 读取成功，数据已在缓冲区，等待下一次可写事件发送
            // 如果文件还没读完，返回 true 表示活跃
            return true;
        } else {
            // fread 返回 0 或 错误
            if (ferror(fp)) {
                fclose(fp);
                fp = NULL;
                return false;
            }

            fclose(fp);
            fp = NULL;

            if (io->w.off == 0) {
                // 缓冲区也空了，传输彻底完成
                //_CC_UNSET_BIT(_CC_EVENT_WRITABLE_, e->flags);
                send_io_file_finish(io);
            }
            // 如果缓冲区还有数据（刚才读的或之前剩余的），需要继续发送
        }
    }
    return true;
}

static bool_t _do_event_handler(_cc_async_event_t *async, _cc_event_t *e, const uint32_t which) {
    if (which & _CC_EVENT_CONNECT_) {
        char path[_CC_MAX_PATH_];
        printf("connected event %d.\n", (int)(e->ident & 0xFFFF));
        _snprintf(path, _cc_countof(path), "/opt%.*s", (int)upload_file.length, upload_file.file);
        fp = fopen(path,"rb");
        if (fp == NULL) {
            printf("open %s file fail.\n", path);
            return false;
        }
        e->data = (uintptr_t)_cc_alloc_io_buffer(_CC_IO_BUFFER_SIZE_);
        send_io_file((_cc_io_buffer_t *)e->data);
        _CC_SET_BIT(_CC_EVENT_WRITABLE_, e->flags);
        return true;
    } else if (which & _CC_EVENT_CLOSED_) {
        printf("closed event %d.\n", (int)(e->ident & 0xFFFF));
        quit = 1;
        if (e->data) {
            _cc_free_io_buffer((_cc_io_buffer_t *)e->data);
            e->data = 0;
        }

        if (fp) {
            fclose(fp);
            fp = NULL;
        }
        return false;
    } else if (which & _CC_EVENT_READABLE_) {
        printf("readable event %d.\n", (int)(e->ident & 0xFFFF));
        byte_t buf[_CC_IO_BUFFER_SIZE_];
        int off = _cc_recv(e->fd, buf, _cc_countof(buf));
        if (off < 0) {
            printf("%d recv fail.\n", (int)(e->ident & 0xFFFF));
            return false;
        } else if (off == 0) {
            printf("%d client close.\n", (int)(e->ident & 0xFFFF));
            return false;
        }
        buf[off] = 0;
        printf("%d: %.*s", (int)(e->ident & 0xFFFF), off, buf);
    }

    if (which & _CC_EVENT_WRITABLE_) {
        //printf("writable event %d\n", (int)(e->ident & 0xFFFF));
        //_CC_UNSET_BIT(_CC_EVENT_WRITABLE_, e->flags);
        return handle_file_send(e);
    }

    if (which & _CC_EVENT_TIMEOUT_) {
        printf("timeout event %d\n", (int)(e->ident & 0xFFFF));
        quit = 1;
        return false;
    }

    return true;
}

bool_t _connect_server(const tchar_t *host, uint16_t port) {
    struct sockaddr_in sa;
    _cc_event_t *event;
    _cc_async_event_t *async = _cc_get_async_event();
    _cc_assert(async != NULL);

    event = _cc_alloc_event(async, _CC_EVENT_CONNECT_|_CC_EVENT_TIMEOUT_|_CC_EVENT_READABLE_);
    _cc_assert(event != NULL);
    if (event == NULL) {
        return false;
    }

    event->timeout = 10000;
    event->callback = _do_event_handler;

    _cc_inet_ipv4_addr(&sa, host, port);
    printf("connect to %s:%d!\n",host,port);
    if (!_cc_tcp_connect(async, event, (_cc_sockaddr_t *)&sa, sizeof(struct sockaddr_in))) {
        _cc_free_event(async, event);
        quit = 1;
        return false;
    }
    return true;
}

int main (int argc, char * const argv[]) {
    _cc_async_event_t async;
    if (_cc_register_select(&async) == false) {
        printf("Failed to register select.\n");
        return -1;
    }

    _connect_server(_T("127.0.0.1"), 5500);

    while (quit == 0) {
        async.wait(&async, 100);
    }

    async.free(&async);
    return 0;
}
