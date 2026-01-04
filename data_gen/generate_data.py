import csv
import random
import math

# ตั้งค่า
SAMPLE_RATE = 62.5 # Hz (ความถี่ในการเก็บข้อมูล)
DURATION = 10      # วินาที (เก็บข้อมูลนานเท่าไหร่ต่อไฟล์)
TOTAL_SAMPLES = int(SAMPLE_RATE * DURATION)

def generate_normal_data(filename):
    with open(filename, 'w', newline='') as csvfile:
        writer = csv.writer(csvfile)
        # Header ของ Edge Impulse
        writer.writerow(['timestamp', 'accX', 'accY', 'accZ'])
        
        for i in range(TOTAL_SAMPLES):
            timestamp = i * (1000 / SAMPLE_RATE)
            # ข้อมูลปกติ: นิ่งๆ แต่มี Noise นิดหน่อย (เซนเซอร์จริงไม่เคยนิ่งสนิท)
            accX = random.uniform(-0.5, 0.5)
            accY = random.uniform(-0.5, 0.5)
            accZ = 9.81 + random.uniform(-0.5, 0.5) 
            writer.writerow([timestamp, accX, accY, accZ])
    print(f"✅ Created {filename} (Normal vibration)")

def generate_attack_data(filename):
    with open(filename, 'w', newline='') as csvfile:
        writer = csv.writer(csvfile)
        writer.writerow(['timestamp', 'accX', 'accY', 'accZ'])
        
        for i in range(TOTAL_SAMPLES):
            timestamp = i * (1000 / SAMPLE_RATE)
            # ข้อมูลโจมตี: เหวี่ยงแรงๆ สลับไปมา
            if random.random() > 0.8: # 20% โอกาสเกิดแรงกระแทก
                accX = random.uniform(-20.0, 20.0)
                accY = random.uniform(-20.0, 20.0)
                accZ = random.uniform(-20.0, 20.0)
            else:
                # ช่วงพัก (สั่นเบาๆ)
                accX = random.uniform(-2.0, 2.0)
                accY = random.uniform(-2.0, 2.0)
                accZ = 9.81 + random.uniform(-5.0, 5.0)
            
            writer.writerow([timestamp, accX, accY, accZ])
    print(f"✅ Created {filename} (Attack patterns)")

# สร้างไฟล์ข้อมูล
if __name__ == "__main__":
    generate_normal_data('normal_movement.csv')
    generate_attack_data('attack_movement.csv')