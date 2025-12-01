#include <iostream>
#include <string>
#include <cstring>      // 用于 memset
#include <fstream>      // 用于文件流 (ifstream)

// --- POSIX (Ubuntu/Linux/macOS) 头文件 ---
#include <sys/types.h>
#include <sys/socket.h> // socket, connect
#include <netinet/in.h> // struct sockaddr_in
#include <arpa/inet.h>  // inet_pton, htons
#include <unistd.h>     // close 和 sleep()

// --- 配置 ---
const char* SERVER_IP = "124.221.252.139";
const int SERVER_PORT = 30540;
const char* FILE_TO_SEND = "test_100mb.json";

std::string FILENAME_TO_SEND = "./data.json"; 
const int BUFFER_SIZE = 1024; // 每次发送的“分组”大小 (1KB)
const char* EOF_SIGNAL = "EOF_TRANSFER_COMPLETE"; // 3. 结束信号
/**
 * @brief 辅助函数：创建一个新的 socket 并连接到服务器
 * @param server_addr 预先填充好的服务器地址结构
 * @return 成功则返回 socket 描述符，失败则返回 -1
 */
int create_and_connect(const struct sockaddr_in& server_addr) {
    // --- 1. 创建 Socket ---
    int client_socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (client_socket == -1) {
        std::cerr << "[错误] socket() 创建失败。\n";
        return -1;
    }

    // --- 2. 连接 (connect) 到服务器 ---
    // (注意：这里为了演示简单，移除了重试逻辑。
    //  如果需要，你也可以把上一版的重试循环放在这里。)
    if (connect(client_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) == -1) {
        std::cerr << "[错误] connect() 失败。服务器是否运行？\n";
        close(client_socket); // 别忘了关闭创建失败的 socket
        return -1;
    }
    
    // std::cout << "[调试] TCP 连接已建立。\n";
    return client_socket;
}
bool send_all(int sock, const char* buffer, size_t length) {
    size_t total_sent = 0;
    while (total_sent < length) {
        // 尝试发送剩余的所有数据
        ssize_t bytes_sent = send(sock, buffer + total_sent,length - total_sent , 0);
        
        if (bytes_sent == -1) {
            // 发生套接字错误
            std::cerr << "send() 失败。\n";
            return false;
        }
        printf("本次实际发送了 %zd 字节数据。\n",bytes_sent);
        total_sent += bytes_sent;
    }
    return true;
}
int main() {
    
    // --- 1. 准备服务器地址结构 (只需一次) ---
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr)); 
    server_addr.sin_family = AF_INET;           
    server_addr.sin_port = htons(SERVER_PORT); 
    if (inet_pton(AF_INET, SERVER_IP, &server_addr.sin_addr) <= 0) {
        std::cerr << "IP地址格式无效: " << SERVER_IP << "\n";
        return 1;
    }
    //先发送文件名字
    const char* file_path = "./ggg/abc.json"; // 这就是你要发送的 "名字"
    // --- 3. 打开文件并获取 *总大小* ---
    // (这是协议所必需的)
    std::ifstream file(FILE_TO_SEND, std::ios::binary | std::ios::ate); // ate = At The End
    if (!file.is_open()) {
        std::cerr << "无法打开文件: " << FILE_TO_SEND << "\n";
        return 1;
    }
    // 获取文件总大小
    std::streamsize file_size = file.tellg(); 
    file.seekg(0, std::ios::beg); // 回到文件开头准备读取
    
    if (file_size == 0) {
        std::cout << "文件为空，不发送。\n";
        file.close();
        return 0;
    }
    std::cout << "正在连接到服务器..." << std::endl;
    int client_socket = create_and_connect(server_addr);
    if (client_socket == -1) {
        std::cerr << "连接服务器失败。\n";
        file.close();
        return 1;
    }
    std::cout << "连接成功！准备发送元数据..." << std::endl;
    try {
        // --- 5. 协议第 1 步: 发送文件名 ---
        uint32_t name_len = (uint32_t)FILENAME_TO_SEND.length();
        uint32_t name_len_net = htonl(name_len); // 'Host To Network Long'
        if (!send_all(client_socket, (const char*)&name_len_net, sizeof(name_len_net))) {
            throw std::runtime_error("发送文件名长度失败。");
        }

        // 5.2. 发送文件名本体
        if (!send_all(client_socket, FILENAME_TO_SEND.c_str(), name_len)) {
            throw std::runtime_error("发送文件名本体失败。");
        }
        std::cout << "[协议 1] 文件名 (" << FILENAME_TO_SEND << ") 已发送。\n";
        // --- 6. 协议第 2 步: 发送文件内容 ---
        
        // 6.1. 发送文件内容长度 (8 字节, 网络字节序)
        // htobe64 = "Host To Big-Endian 64-bit" (Python的'!'就是大端)
        uint64_t file_len_net = htobe64((uint64_t)file_size); 
        if (!send_all(client_socket, (const char*)&file_len_net, sizeof(file_len_net))) {
            throw std::runtime_error("发送文件内容长度失败。");
        }
        std::cout << "[协议 2] 文件总大小 (" << file_size << " 字节) 已发送。\n";
        // 6.2. (核心逻辑) 循环读取文件，并使用 send_all 发送
        char buffer[BUFFER_SIZE];
        long long total_bytes_sent = 0;
        
        // (注意) 这是 C++ 读取文件的正确循环方式！
        while (file.read(buffer, BUFFER_SIZE) || file.gcount() > 0) 
        {
            std::streamsize bytes_read = file.gcount();
            if (bytes_read == 0) {
                break;
            }

            // 使用 send_all 来确保 'bytes_read' 字节被完整发送！
            if (!send_all(client_socket, buffer, bytes_read)) {
                throw std::runtime_error("发送文件块时失败。");
            }
            
            total_bytes_sent += bytes_read;
            std::cout << "已发送 " << total_bytes_sent << " / " << file_size << " 字节...\r";
        }
        std::cout << "\n文件内容发送完毕。\n";


    } catch (const std::exception& e) {
        std::cerr << "传输中发生错误: " << e.what() << "\n";
        // 即使出错，也要关闭
        file.close();
        close(client_socket);
        return 1;
    }

    // --- 7. (关键) 所有数据发送完毕，关闭 *唯一的* 连接 ---
    file.close();
    // C. 立即关闭这个最后的连接
    close(client_socket);
    // --- 5. 清理 ---
    return 0;
    std::cout << "全部完成，连接已关闭。\n";
    return 0;
}