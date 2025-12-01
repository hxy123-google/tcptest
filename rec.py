import socket
import os
import struct
import sys

# recv_all 辅助函数 (不变，它太重要了)
def recv_all(sock, length):
    chunks = []
    bytes_received = 0
    while bytes_received < length:
        bytes_to_recv = length - bytes_received
        chunk = sock.recv(min(bytes_to_recv, 4096))
        if not chunk:
            raise EOFError(f"连接意外关闭：期望 {length} 字节, 但只收到 {bytes_received} 字节")
        chunks.append(chunk)
        bytes_received += len(chunk)
    return b''.join(chunks)

def tcp_file_receiver():
    HOST = '0.0.0.0'
    PORT = 12345
    BUFFER_SIZE = 4096

    # 1. (关键) 必须在 try 之外声明，以便 finally 能访问到
    server_socket = None
    client_socket = None 
    
    try:
        # --- 准备服务器套接字 ---
        server_socket = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        server_socket.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        server_socket.bind((HOST, PORT))
        server_socket.listen(1)
        print(f"[*] 服务器启动，正在监听 {HOST}:{PORT}")

        # --- 接受客户端连接 ---
        client_socket, client_address = server_socket.accept()
        print(f"[*] 客户端 {client_address} 已连接。")

        # 2. (核心) 手动替换 'with client_socket:'
        #    我们必须用 try...finally 来“保护” client_socket
        try:
            # --- 协议第 1 步: 接收“文件名” ---
            print("[协议 1] 正在等待 4 字节的文件名长度...")
            name_len_bytes = recv_all(client_socket, 4)
            (name_len,) = struct.unpack('!I', name_len_bytes)
            print(f"[*] 收到的文件名长度: {name_len}")

            filename_bytes = recv_all(client_socket, name_len)
            filename = filename_bytes.decode('utf-8')
            print(f"[*] 收到的文件名: {filename}")
            # --- (新) 协议第 1.5 步: 在打开文件前，确保目录存在 ---
            try:
                # 2. 从文件名(如 ./a/b/c.txt) 提取目录名 (./a/b)
                dir_path = os.path.dirname(filename)

                # 3. 如果目录名不是空的 (例如，如果文件名只是 "c.txt", dir_path会是'')
                #    我们就创建它。
                if dir_path:
                    # exist_ok=True 保证了“如果目录已存在，也不要报错”
                    print(f"[*] 正在确保目录 {dir_path} 存在...")
                    os.makedirs(dir_path, exist_ok=True)
            except OSError as e:
                # 如果因为“权限不够”等原因创建目录失败，必须报错
                print(f"[!] 创建目录 {dir_path} 失败: {e}")
                raise # 抛出异常，停止传输
            # --- (新) 逻辑结束 ---
            # --- 协议第 2 步: 接收“文件内容” ---
            print("[协议 2] 正在等待 8 字节的文件内容长度...")
            file_len_bytes = recv_all(client_socket, 8)
            (file_len,) = struct.unpack('!Q', file_len_bytes)
            print(f"[*] 收到的文件大小: {file_len} 字节")
            
            # 3. (核心) 手动替换 'with open(filename, 'wb') as f:'
            #    必须在 try 之外声明 'f'
            f = None
            try:
                f = open(filename, 'wb') # 3.1 手动打开
                print("[协议 3] 开始接收文件内容...")
                
                bytes_left = file_len
                while bytes_left > 0:
                    read_size = min(BUFFER_SIZE, bytes_left)
                    chunk = client_socket.recv(read_size)
                    
                    if not chunk:
                        raise EOFError("连接在传输文件内容时丢失。")
                        
                    f.write(chunk) # 3.2 使用
                    bytes_left -= len(chunk)
                    
                    percent = (file_len - bytes_left) / file_len * 100
                    sys.stdout.write(f"\r[*] 接收中... {percent:.1f}%")
                    sys.stdout.flush()
                
            finally:
                # 3.3 手动关闭 (无论 'try' 是否崩溃)
                if f:
                    f.close()
                    print(f"\n[*] 文件 {filename} 已关闭。")
            
            print(f"[!] 文件 {filename} 接收完毕！")
            return filename # 成功时返回

        finally:
            # 2.3 手动关闭 (无论 'try' 是否崩溃)
            if client_socket:
                client_socket.close()
                print("[*] 客户端套接字已关闭。")

    # 4. (关键) 这是您说的“Catch”部分，用于处理“预期内的”错误
    except (EOFError, struct.error, socket.error) as e:
        print(f"\n[!] 传输过程中发生错误: {e}")
        return None 
    except KeyboardInterrupt:
        print("\n[*] 服务器被手动中断...")
        return None
    
    # 5. (关键) 这是最外层的“清理”
    #    无论上面是成功(return)还是失败(except)，它都必须关闭“服务器”
    finally:
        if server_socket:
            server_socket.close()
            print("[*] 服务器套接字已关闭。")

# --- main 块 (不变) ---
if __name__ == "__main__":
    print("--- 启动文件接收服务 ---")
    completed_path = tcp_file_receiver()
    if completed_path:
        print(f"\n--- 服务完成 ---")
        print(f"成功接收到的文件路径是: {completed_path}")
    else:
        print("\n--- 服务已退出（或失败） ---")