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
const int SERVER_PORT = 12345;
const char* FILE_TO_SEND = "test_100mb.json"; 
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

    // --- 步骤 2: 建立“第一次”连接，专门用于发送文件名 ---
    std::cout << "正在连接服务器以发送文件名..." << std::endl;
    int client_socket = create_and_connect(server_addr); // 注意：变量名是 client_socket

    if (client_socket == -1) {
        std::cerr << "连接失败：无法发送文件名。\n";
        return 1; // 退出程序
    }

    // --- 步骤 3: 发送文件名 (不是文件内容) ---
    std::cout << "已连接。正在发送文件名: " << file_path << std::endl;

    // 你的代码 send(client_socket, buffer, bytes_read, 0) 是用来发"文件内容"的
    // 正确的发送 "文件名" 的代码是：
    ssize_t bytes_sent = send(client_socket, 
                            file_path,        // 1. 数据：是文件名字符串
                            strlen(file_path),  // 2. 长度：是字符串的长度
                            0);               // 3. 标志

    if (bytes_sent == -1) {
        std::cerr << "send() 文件名失败。\n";
    } else {
        std::cout << "文件名发送成功 (" << bytes_sent << " 字节)。\n";
    }
    // --- 2. 打开文件 (只需一次) ---
    std::ifstream file(FILE_TO_SEND, std::ios::binary);
    if (!file.is_open()) {
        std::cerr << "无法打开文件: " << FILE_TO_SEND << "\n";
        return 1;
    }
    std::cout << "文件 " << FILE_TO_SEND << " 已打开，准备分块发送...\n";

    // --- 3. 准备缓冲区 ---
    char buffer[BUFFER_SIZE];
    long long total_bytes_sent = 0;
    int chunk_index = 0; // 块计数器

    // --- 4. 循环读取文件并发送 (核心逻辑) ---
    while (!file.eof()) {
        // A. 从文件读取一块数据
        file.read(buffer, BUFFER_SIZE);
        std::streamsize bytes_read = file.gcount();

        if (bytes_read == 0) {
            break; // 文件读取完毕
        }
        
        std::cout << "准备发送第 " << ++chunk_index << " 块数据 (" << bytes_read << " 字节)..." << std::endl;

        // B. (循环内部) 建立一个新的 TCP 连接
        int client_socket = create_and_connect(server_addr);
        
        if (client_socket == -1) {
            std::cerr << "第 " << chunk_index << " 块数据连接失败，停止发送。\n";
            file.close();
            return 1; // 发生错误，退出
        }

        // C. (循环内部) 发送这一块数据
        ssize_t bytes_sent = send(client_socket, buffer, bytes_read, 0);
        if (bytes_sent == -1) {
            std::cerr << "第 " << chunk_index << " 块数据 send() 失败。\n";
        } else {
            // std::cout << "第 " << chunk_index << " 块发送成功。\n";
            total_bytes_sent += bytes_sent;
        }
        // D. (循环内部) 立即关闭 TCP 连接 (用完即弃)
        // std::cout << "[调试] TCP 连接正在关闭。\n";
        close(client_socket);

        // （可选）如果发送太快，服务器可能来不及处理，可以加个短暂休眠
        usleep(10000); // 休眠 10 毫秒
    }
    file.close(); 
    std::cout << "\n[阶段 3] 正在连接服务器以发送“结束信号”..." << std::endl;
    int eof_socket = create_and_connect(server_addr);
    if (eof_socket == -1) {
        std::cerr << "连接失败：无法发送“结束信号”。\n";
        return 1; // 严格来说，这里失败了文件也传完了，但 Python 不知道
    }

    // B. 发送这个“结束信号”字符串
    bytes_sent = send(eof_socket, EOF_SIGNAL, strlen(EOF_SIGNAL), 0);
    if (bytes_sent == -1) {
        std::cerr << "send() “结束信号”失败。\n";
    } else {
        std::cout << "“结束信号”发送成功。\n";
    }

    // C. 立即关闭这个最后的连接
    close(eof_socket);
    std::cout << "\n文件发送完毕。\n";
    std::cout << "总共发送了 " << total_bytes_sent << " 字节，";
    std::cout << "共 " << chunk_index << " 个 TCP 连接。\n";

    // --- 5. 清理 ---
    return 0;
}