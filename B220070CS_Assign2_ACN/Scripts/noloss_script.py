import pandas as pd
import matplotlib.pyplot as plt
import os

# === Reading CSV file of flow results ===
df = pd.read_csv("no-loss.csv")

# === Classifying flows into TCP variants ===
def classify_variant(row):
    if ("PC1" in row['Source'] and "PC2" in row['Destination']) or ("PC2" in row['Source'] and "PC1" in row['Destination']):
        return "TCP HighSpeed"
    elif ("STA1" in row['Source'] and "AP1" in row['Destination']) or ("AP2" in row['Source'] and "STA2" in row['Destination']):
        return "TCP Westwood"
    else:
        return None

df["Variant"] = df.apply(classify_variant, axis=1)
df = df.dropna(subset=["Variant"])  

# === Computing average metrics per TCP variant ===
avg_metrics = df.groupby("Variant").agg({
    "Throughput(Mbps)": "mean",
    "AvgDelay(ms)": "mean",
    "PacketLoss(%)": "mean"
}).reset_index()

print("\n=== Average Metrics by TCP Variant ===")
print(avg_metrics)

# === Adding final compilated results to CSV file ===
combined_data = avg_metrics.copy()
combined_data["LossCondition"] = "No Loss"
combined_data = combined_data[["LossCondition", "Variant", "Throughput(Mbps)", "AvgDelay(ms)", "PacketLoss(%)"]]

csv_path = "metric_results.csv"

if os.path.exists(csv_path):
    existing_data = pd.read_csv(csv_path)
    merged_data = pd.concat([existing_data, combined_data], ignore_index=True)
    merged_data.to_csv(csv_path, index=False)
    print(f"\nAppended results to '{csv_path}'")
else:
    combined_data.to_csv(csv_path, index=False)
    print(f"\nCreated '{csv_path}' with throughput, delay, and packet loss results")

# === Plotting each metric separately ===
plt.style.use('seaborn-v0_8-whitegrid')
colors = ['#4C72B0', '#55A868']  

# ---- Throughput plot ----
plt.figure(figsize=(6,4))
plt.bar(avg_metrics["Variant"], avg_metrics["Throughput(Mbps)"], color=colors)
plt.ylabel("Throughput (Mbps)")
plt.title("Average Throughput per TCP Variant")
plt.tight_layout()
plt.savefig("noloss-throughput.png", dpi=300)
plt.show()

# ---- Delay plot ----
plt.figure(figsize=(6,4))
plt.bar(avg_metrics["Variant"], avg_metrics["AvgDelay(ms)"], color=colors)
plt.ylabel("Average End-to-End Delay (ms)")
plt.title("Average Delay per TCP Variant")
plt.tight_layout()
plt.savefig("noloss-delay.png", dpi=300)
plt.show()

# ---- Packet Loss plot ----
plt.figure(figsize=(6,4))
plt.bar(avg_metrics["Variant"], avg_metrics["PacketLoss(%)"], color=colors)
plt.ylabel("Packet Loss Ratio (%)")
plt.title("Average Packet Loss per TCP Variant")
plt.tight_layout()
plt.savefig("noloss-loss.png", dpi=300)
plt.show()

