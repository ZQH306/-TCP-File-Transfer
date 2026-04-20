#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>

#pragma pack(push, 1)
typedef struct {
    char name[101];
    uint32_t mode;
    uint64_t size;
} file_info_t;
#pragma pack(pop)

// 接收指定长度的数据（保证完整接收）
int recv_full(int sock, void *buf, size_t len) {
    char *ptr = (char *)buf;
    size_t remain = len;
    while (remain > 0) {
        ssize_t ret = read(sock, ptr, remain);
        if (ret <= 0) {
            if (ret == 0)
                fprintf(stderr, "连接已关闭，接收不完整\n");
            else
                perror("recv_full error");
            return -1;
        }
        ptr += ret;
        remain -= ret;
    }
    return 0;
}

// 接收单个文件（包括信息头和数据）
int receive_one_file(int sock, int file_index) {
    file_info_t finfo;
    
    // 接收文件信息结构体
    if (recv_full(sock, &finfo, sizeof(finfo)) == -1) {
        return -1;  // 连接关闭或错误
    }
    
    // 确保文件名以 '\0' 结尾
    finfo.name[100] = '\0';
    
    // 直接使用接收到的值（假设服务器使用主机字节序，若服务器使用网络字节序则需转换）
    uint32_t mode = finfo.mode;
    uint64_t size = finfo.size;
    
    // 可选：检查是否为结束标志（例如 size == 0 表示没有更多文件）
    if (size == 0) {
        printf("收到结束标志，文件传输完毕。\n");
        return 0;  // 正常结束
    }
    
    printf("\n[文件 #%d] 接收文件信息：\n", file_index);
    printf("  文件名: %s\n", finfo.name);
    printf("  权限模式: 0%o\n", mode);
    printf("  文件大小: %lu 字节\n", (unsigned long)size);
    
    // 打开本地文件（若同名则覆盖）
    FILE *fp = fopen(finfo.name, "wb");
    if (!fp) {
        perror("打开文件失败");
        // 跳过这个文件的数据，继续接收下一个？这里选择直接返回错误并退出
        return -1;
    }
    
    // 接收文件内容
    char buffer[8192];
    uint64_t remaining = size;
    while (remaining > 0) {
        size_t to_read = (remaining > sizeof(buffer)) ? sizeof(buffer) : (size_t)remaining;
        if (recv_full(sock, buffer, to_read) == -1) {
            fprintf(stderr, "接收文件数据失败\n");
            fclose(fp);
            return -1;
        }
        fwrite(buffer, 1, to_read, fp);
        remaining -= to_read;
        printf("\r  接收进度: %.2f%%", (double)(size - remaining) / size * 100);
        fflush(stdout);
    }
    printf("\n  文件 %s 接收完成！\n", finfo.name);
    
    fclose(fp);
    return 1;  // 成功接收一个文件
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "用法: %s <服务器IP> <端口>\n", argv[0]);
        exit(1);
    }
    
    // 创建套接字
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock == -1) {
        perror("socket创建失败");
        exit(1);
    }
    
    // 连接服务器
    struct sockaddr_in srv_addr;
    srv_addr.sin_family = AF_INET;
    srv_addr.sin_addr.s_addr = inet_addr(argv[1]);
    srv_addr.sin_port = htons(atoi(argv[2]));
    
    if (connect(sock, (struct sockaddr *)&srv_addr, sizeof(srv_addr)) == -1) {
        perror("连接失败");
        close(sock);
        exit(1);
    }
    printf("已连接到服务器 %s:%s，等待接收多个文件...\n", argv[1], argv[2]);
    
    int file_count = 0;
    while (1) {
        int ret = receive_one_file(sock, file_count + 1);
        if (ret == 1) {
            file_count++;
        } else if (ret == 0) {
            // 正常结束（例如收到 size=0 的结束标志）
            break;
        } else {
            // 出错或连接关闭
            if (file_count == 0) {
                fprintf(stderr, "未接收到任何文件，可能服务器未发送数据或连接异常。\n");
            } else {
                printf("\n所有文件接收完毕，共接收 %d 个文件。\n", file_count);
            }
            break;
        }
    }
    
    close(sock);
    return 0;
}