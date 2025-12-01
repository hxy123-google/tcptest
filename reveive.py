import socket
import os

# 1. 定义一个 C++ 和 Python 都认识的“结束信号”
EOF_SIGNAL = "EOF_TRANSFER_COMPLETE" 

def tcp_file_receiver():
    """
    一个完整的TCP服务器。
    它会持续运行，直到C++客户端发送一个EOF_SIGNAL。
    当收到EOF_SIGNAL时，这个函数会 'return' 接收到的文件路径。
    """
    HOST = '0.0.0.0'
    PORT = 12345
    BUFFER_SIZE = 4096

    # 这是服务器的“记忆”，用来存储 C++ 第一次发来的文件名
    g_current_save_path = None 
    
    server_socket = None

    try:
        server_socket = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        server_socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        server_socket.bind((HOST, PORT))
        server_socket.listen(5)
        print(f"[*] 服务器启动，正在监听 {HOST}:{PORT}")
        print(f"[*] 等待 C++ 客户端发送 .json 路径...")

        # 2. 持续运行的服务器主循环
        while True:
            client_socket, client_address = server_socket.accept()
            with client_socket:
                data = client_socket.recv(BUFFER_SIZE)
                if not data:
                    continue

                # 3. 尝试解码，判断连接的“类型”
                decoded_data = ""
                is_path = False
                is_eof = False

                try:
                    decoded_data = data.decode('utf-8').strip()
                    if decoded_data == EOF_SIGNAL:
                        is_eof = True
                    elif decoded_data.endswith(".json"):
                        is_path = True
                except UnicodeDecodeError:
                    # 如果解码失败，它 100% 是“文件内容”，不是“路径”或“EOF”
                    pass

                # --- 4. 核心逻辑：根据“连接类型”执行不同操作 ---

                if is_eof:
                    # --- C. 收到“结束信号” ---
                    print(f"\n[!] 收到来自 {client_address} 的“传输结束”信号！")
                    
                    if g_current_save_path:
                        print(f"[*] 文件 {g_current_save_path} 接收完毕。")
                        path_to_return = g_current_save_path
                        g_current_save_path = None # 清空“记忆”，为下一个文件做准备
                        
                        # 【这就是你的要求】
                        # 返回路径，这将退出函数
                        return path_to_return 
                    else:
                        print("[!] 收到 EOF 信号，但没有正在接收的文件。")
                
                elif is_path:
                    # --- A. 收到“文件名”连接 ---
                    print(f"\n[!] 这是一个“文件名”连接。")
                    g_current_save_path = decoded_data # 1. 记住这个文件名
                    
                    try:
                        # 2. 【执行你要求的“创建或清空”】
                        with open(g_current_save_path, 'w') as f:
                            pass
                        print(f"[*] 文件 {g_current_save_path} 已准备就绪。")
                    except Exception as e:
                        print(f"[!] 操作文件 {g_current_save_path} 出错: {e}")
                        g_current_save_path = None # 出错了，清空“记忆”

                else:
                    # --- B. 收到“文件内容”连接 ---
                    print(f"[->] 这是一个“文件内容”连接。")
                    
                    if g_current_save_path is None:
                        # 如果 C++ 还没发文件名，就发内容，我们不知道存哪里
                        print("[!] 错误：收到了文件内容，但还不知道要保存在哪里！")
                        print("[!] C++ 客户端必须先发送一次 .json 文件名。")
                        continue

                    # 3. (关键) 把原始的 'data' (bytes) 追加(append)到文件
                    try:
                        with open(g_current_save_path, 'ab') as f: # 'ab' = 追加二进制
                            f.write(data)
                        print(f"[->] 成功追加 {len(data)} 字节")
                    except Exception as e:
                        print(f"[!] 写入文件 {g_current_save_path} 时出错: {e}")

    except KeyboardInterrupt:
        print("\n[*] 服务器被手动中断...")
        return None # 如果被中断，返回 None
    finally:
        if server_socket:
            server_socket.close()
            print("[*] 服务器套接字已关闭。")

# --- 5. 添加 main 块来运行这个函数 ---
if __name__ == "__main__":
    print("--- 启动文件接收服务 ---")
    
    # 这个函数会一直运行，直到它接收到 EOF 信号并 'return'
    completed_path = tcp_file_receiver()
    
    if completed_path:
        print(f"\n--- 服务完成 ---")
        print(f"成功接收到的文件路径是: {completed_path}")
    else:
        print("\n--- 服务已退出 ---")