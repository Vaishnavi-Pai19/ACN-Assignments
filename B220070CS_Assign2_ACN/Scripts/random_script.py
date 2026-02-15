import pandas as pd
import matplotlib.pyplot as plt
import os

# === Loading CSV file ===
df = pd.read_csv("random-loss.csv")

# === Separating TCP Westwood and TCP HighSpeed flows ===
tcp_westwood = df[
    ((df["Source"] == "STA1") & (df["Destination"] == "AP1")) |
    ((df["Source"] == "AP2") & (df["Destination"] == "STA2"))
]

tcp_highspeed = df[
    ((df["Source"] == "PC1") & (df["Destination"] == "PC2")) |
    ((df["Source"] == "PC2") & (df["Destination"] == "PC1"))
]

# === Computing averages for each TCP variant ===
westwood_avg = tcp_westwood[["Throughput(Mbps)", "AvgDelay(ms)", "PacketLoss(%)"]].mean()
highspeed_avg = tcp_highspeed[["Throughput(Mbps)", "AvgDelay(ms)", "PacketLoss(%)"]].mean()

# === Combining results into one table ===
compare_df = pd.DataFrame({
    "Metric": ["Throughput (Mbps)", "End-to-End Delay (ms)", "Packet Loss Ratio (%)"],
    "TCP HighSpeed": [highspeed_avg["Throughput(Mbps)"], highspeed_avg["AvgDelay(ms)"], highspeed_avg["PacketLoss(%)"]],
    "TCP Westwood": [westwood_avg["Throughput(Mbps)"], westwood_avg["AvgDelay(ms)"], westwood_avg["PacketLoss(%)"]]
})

# === Printing summary ===
print("\n=== TCP HighSpeed vs TCP Westwood (Random Scenario) ===")
print(compare_df.set_index("Metric").T.to_string())

# === Adding final compilated results to CSV file ===
combined_data = pd.DataFrame({
    "LossCondition": ["Random Loss", "Random Loss"],
    "Variant": ["TCP HighSpeed", "TCP Westwood"],
    "Throughput(Mbps)": [
        highspeed_avg["Throughput(Mbps)"],
        westwood_avg["Throughput(Mbps)"]
    ],
    "AvgDelay(ms)": [
        highspeed_avg["AvgDelay(ms)"],
        westwood_avg["AvgDelay(ms)"]
    ],
    "PacketLoss(%)": [
        highspeed_avg["PacketLoss(%)"],
        westwood_avg["PacketLoss(%)"]
    ]
})

csv_path = "metric_results.csv"

if os.path.exists(csv_path):
    existing = pd.read_csv(csv_path)
    combined = pd.concat([existing, combined_data], ignore_index=True)
    combined.to_csv(csv_path, index=False)
    print(f"\nAppended Random Loss results to '{csv_path}'")
else:
    combined_data.to_csv(csv_path, index=False)
    print(f"\nCreated '{csv_path}' with Random Loss results")

# === Throughput plot ===
plt.figure(figsize=(6, 4))
plt.bar(["TCP HighSpeed", "TCP Westwood"],
        [highspeed_avg["Throughput(Mbps)"], westwood_avg["Throughput(Mbps)"]],
        color=['indianred', 'steelblue'])
plt.title("Throughput (Mbps): TCP HighSpeed vs TCP Westwood (Random)")
plt.ylabel("Throughput (Mbps)")
plt.grid(axis="y", linestyle="--", alpha=0.6)
plt.tight_layout()
plt.savefig("random-throughput.png", dpi=300)
plt.show()

# === Delay plot ===
plt.figure(figsize=(6, 4))
plt.bar(["TCP HighSpeed", "TCP Westwood"],
        [highspeed_avg["AvgDelay(ms)"], westwood_avg["AvgDelay(ms)"]],
        color=['indianred', 'steelblue'])
plt.title("End-to-End Delay (ms): TCP HighSpeed vs TCP Westwood (Random)")
plt.ylabel("Average Delay (ms)")
plt.grid(axis="y", linestyle="--", alpha=0.6)
plt.tight_layout()
plt.savefig("random-delay.png", dpi=300)
plt.show()

# === Packet Loss plot ===
plt.figure(figsize=(6, 4))
plt.bar(["TCP HighSpeed", "TCP Westwood"],
        [highspeed_avg["PacketLoss(%)"], westwood_avg["PacketLoss(%)"]],
        color=['indianred', 'steelblue'])
plt.title("Packet Loss Ratio (%): TCP HighSpeed vs TCP Westwood (Random)")
plt.ylabel("Packet Loss (%)")
plt.grid(axis="y", linestyle="--", alpha=0.6)
plt.tight_layout()
plt.savefig("random-loss.png", dpi=300)
plt.show()
