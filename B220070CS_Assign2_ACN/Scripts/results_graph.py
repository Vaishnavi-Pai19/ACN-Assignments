import pandas as pd
import matplotlib.pyplot as plt
import numpy as np

# === Loading CSV file ===
df = pd.read_csv("metric_results.csv")

# === Ensuring proper order of Loss Conditions ===
order = ["No Loss", "Congestion Loss", "Random Loss", "Both Loss"]
df["LossCondition"] = pd.Categorical(df["LossCondition"], categories=order, ordered=True)
df = df.sort_values("LossCondition")

# === Pivot for grouped plotting ===
throughput_df = df.pivot(index="LossCondition", columns="Variant", values="Throughput(Mbps)")
delay_df = df.pivot(index="LossCondition", columns="Variant", values="AvgDelay(ms)")
loss_df = df.pivot(index="LossCondition", columns="Variant", values="PacketLoss(%)")

# === Colors and bar settings ===
colors = ['indianred', 'steelblue']
bar_width = 0.35
x = np.arange(len(order))

# === Throughput Plot ===
plt.figure(figsize=(8, 5))
plt.bar(x - bar_width/2, throughput_df.iloc[:, 0], width=bar_width, label=throughput_df.columns[0], color=colors[0])
plt.bar(x + bar_width/2, throughput_df.iloc[:, 1], width=bar_width, label=throughput_df.columns[1], color=colors[1])
plt.xticks(x, order)
plt.ylabel("Throughput (Mbps)")
plt.title("Throughput under Different Loss Conditions")
plt.grid(axis="y", linestyle="--", alpha=0.6)
plt.legend()
plt.tight_layout()
plt.savefig("throughput_comparison.png", dpi=300)
plt.show()

# === Delay Plot ===
plt.figure(figsize=(8, 5))
plt.bar(x - bar_width/2, delay_df.iloc[:, 0], width=bar_width, label=delay_df.columns[0], color=colors[0])
plt.bar(x + bar_width/2, delay_df.iloc[:, 1], width=bar_width, label=delay_df.columns[1], color=colors[1])
plt.xticks(x, order)
plt.ylabel("Average Delay (ms)")
plt.title("Average End-to-End Delay under Different Loss Conditions")
plt.grid(axis="y", linestyle="--", alpha=0.6)
plt.legend()
plt.tight_layout()
plt.savefig("delay_comparison.png", dpi=300)
plt.show()

# === Packet Loss Plot ===
plt.figure(figsize=(8, 5))
plt.bar(x - bar_width/2, loss_df.iloc[:, 0], width=bar_width, label=loss_df.columns[0], color=colors[0])
plt.bar(x + bar_width/2, loss_df.iloc[:, 1], width=bar_width, label=loss_df.columns[1], color=colors[1])
plt.xticks(x, order)
plt.ylabel("Packet Loss (%)")
plt.title("Packet Loss Ratio under Different Loss Conditions")
plt.grid(axis="y", linestyle="--", alpha=0.6)
plt.legend()
plt.tight_layout()
plt.savefig("packetloss_comparison.png", dpi=300)
plt.show()
