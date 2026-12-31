import cv2
import torch
import socket
import time
import tkinter as tk
from PIL import Image, ImageTk

from mmpose.apis import init_model, inference_topdown

config = "configs/body_2d_keypoint/rtmpose/coco/rtmpose-s_8xb256-420e_coco-256x192.py"

weights = "checkpoints/rtmpose-s_simcc-coco_pt-aic-coco_420e-256x192-8edcf0d7_20230127.pth"

device = "cpu"

if torch.cuda.is_available():
    device = "cuda:0"

model = init_model(config, weights, device=device)

print("模型加载完成")
print("当前计算设备", device)

camera = cv2.VideoCapture(0)

if not camera.isOpened():
    print("摄像头打开失败")
    exit()

window = tk.Tk()
window.title("RTMPose Camera")

preview = tk.Label(window)
preview.pack()

window.protocol("WM_DELETE_WINDOW", camera.release)

sender = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

address = ("127.0.0.1", 5005)

start_time = time.monotonic()

try:
    while camera.isOpened():
        success, frame = camera.read()

        if not success:
            print("读取画面失败")
            break

        results = inference_topdown(model, frame)

        # 每一帧先设置默认值
        normalized_x = 0.5
        valid = 0
        score = 0.0

        if results:
            pred = results[0].pred_instances
            points = pred.keypoints[0]

            # 获取右手腕坐标
            wrist_x = points[10][0]
            wrist_y = points[10][1]

            # 获取图像尺寸
            width = frame.shape[1]
            height = frame.shape[0]

            # 获取右手腕置信度
            score = pred.keypoint_scores[0][10]

            # 判断数据是否有效
            if score >= 0.4 and 0 <= wrist_x < width and 0 <= wrist_y < height:
                normalized_x = 1.0 - wrist_x / width
                valid = 1

        time_ms = int((time.monotonic() - start_time) * 1000)
        message = f"{time_ms},{normalized_x},{valid}"
        sender.sendto(message.encode("utf-8"), address)

        print(message)

        # 在右手腕位置绘制绿色圆点
        if valid == 1:
            cv2.circle(frame, (int(wrist_x), int(wrist_y)),
                       10, (0, 255, 0), -1)

        # 水平镜像翻转
        frame = cv2.flip(frame, 1)

        width = frame.shape[1]
        height = frame.shape[0]

        left_edge = 0.4
        right_edge = 0.6

        left_x = int(width * left_edge)
        right_x = int(width * right_edge)

        # 左侧分界线
        cv2.line(frame,
                 (left_x, 0),
                 (left_x, height - 1),
                 (0, 255, 255),
                 2)

        # 右侧分界线
        cv2.line(frame,
                 (right_x, 0),
                 (right_x, height - 1),
                 (0, 255, 255),
                 2)

        # 显示文字
        font = cv2.FONT_HERSHEY_SIMPLEX
        white = (255, 255, 255)

        cv2.putText(frame, "LEFT",
                    (int(width * 0.15), 65),
                    font, 0.6, white, 2)

        cv2.putText(frame, "STOP",
                    (int(width * 0.5) - 25, 65),
                    font, 0.6, white, 2)

        cv2.putText(frame, "RIGHT",
                    (int(width * 0.75), 65),
                    font, 0.6, white, 2)

        direction = "STOP"
        strength = 0.0
        full_speed_distance = 0.2

        if valid == 0:
            direction = "INVALID"

        elif normalized_x < left_edge:
            direction = "LEFT"

            distance = left_edge - normalized_x
            strength = distance / full_speed_distance

        elif normalized_x > right_edge:
            direction = "RIGHT"

            distance = normalized_x - right_edge
            strength = distance / full_speed_distance

        strength = min(strength, 1.0)

        percent = round(strength * 100)

        text = f"RAW {direction} {percent}%"

        cv2.putText(frame, text, (15, 30),
                    font, 0.7, (0, 255, 255), 2)

        # 转换图像颜色格式
        rgb = cv2.cvtColor(frame, cv2.COLOR_BGR2RGB)

        # 转换为窗口可以显示的图像
        photo = ImageTk.PhotoImage(Image.fromarray(rgb))

        # 更新画面
        preview.configure(image=photo)
        preview.image = photo
        window.update()

finally:
    camera.release()
    sender.close()
    window.destroy()