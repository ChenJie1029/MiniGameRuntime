import socket  # 导入 Python 标准库里的 socket 模块，用于网络通信

address = ("127.0.0.1", 5005)

with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as receiver:
    receiver.bind(address)
    print("[Recv] Listening on 127.0.0.1:5005", flush=True)

    try:
        while True:
            data, _ = receiver.recvfrom(1024)
            print(f"[Recv] {data.decode('utf-8')}", flush=True)
    except KeyboardInterrupt:
        print("\n[Recv] Stopped")

