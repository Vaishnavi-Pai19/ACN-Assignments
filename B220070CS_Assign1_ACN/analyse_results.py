import os
import re
import pandas as pd
import matplotlib.pyplot as plt

# ------------------ Configuration ------------------
base_folder = "results"
output_folder = "tables_and_graphs"

# Creating output folder 
os.makedirs(output_folder, exist_ok=True)

condition_map = {
    "normal": "Normal",
    "latency": "High Latency",
    "bw": "Limited Bandwidth",
    "loss": "Packet Loss"
}

patterns = {
    "total_time": r"total_time:\s*([\d\.]+)\s*s",
    "latency": r"latency:\s*([\d\.]+)\s*s",
    "download_MB": r"download_MB:\s*([\d\.]+)\s*MB",
    "throughput_MBps": r"throughput_MBps:\s*([\d\.]+)\s*MB/s"
}

# ------------------ Extracting all trial data ------------------
all_trials = []

for folder_name in os.listdir(base_folder):
    folder_path = os.path.join(base_folder, folder_name)
    if os.path.isdir(folder_path):
        for filename in os.listdir(folder_path):
            if filename.endswith("_raw.txt") or filename == "curl-format.txt":
                continue
            if filename.endswith(".txt"):
                parts = filename.replace(".txt", "").split("_")
                http_version = parts[0].upper()
                suffix = parts[-1]
                condition = condition_map.get(suffix, suffix.capitalize())

                file_path = os.path.join(folder_path, filename)
                with open(file_path) as f:
                    text = f.read()

                metrics = {key: [float(x) for x in re.findall(pat, text)]
                           for key, pat in patterns.items()}

                if not metrics["total_time"]:
                    continue

                for i in range(len(metrics["total_time"])):
                    all_trials.append([
                        condition,
                        http_version,
                        i + 1,
                        metrics["total_time"][i],
                        metrics["latency"][i],
                        metrics["download_MB"][i],
                        metrics["throughput_MBps"][i]
                    ])

df_trials = pd.DataFrame(all_trials, columns=[
    "Condition", "HTTP", "Trial", "Total_Time(s)", "Latency(s)",
    "Download_MB", "Throughput_MBps"
])

# ------------------ Saving CSV Tables per condition ------------------
for condition in df_trials["Condition"].unique():
    df_cond = df_trials[df_trials["Condition"] == condition].sort_values(by=["HTTP", "Trial"])
    csv_file = os.path.join(output_folder, f"table_{condition.replace(' ', '_')}.csv")
    df_cond.to_csv(csv_file, index=False)
    print(f"Saved CSV table for {condition}: {csv_file}")

# ------------------ Generating table images per condition ------------------
for condition in df_trials["Condition"].unique():
    df_cond = df_trials[df_trials["Condition"] == condition].sort_values(by=["HTTP", "Trial"])
    df_cond_img = df_cond.drop(columns=["Condition"])
    
    fig, ax = plt.subplots(figsize=(10, 4))
    ax.axis('tight')
    ax.axis('off')
    
    table_data = [df_cond_img.columns.tolist()] + df_cond_img.values.tolist()
    table = ax.table(cellText=table_data, loc='center', cellLoc='center', colColours=["#f2f2f2"]*len(df_cond_img.columns))
    table.auto_set_font_size(False)
    table.set_fontsize(9)
    table.auto_set_column_width(col=list(range(len(df_cond_img.columns))))
    
    plt.title(f"Trials Table - {condition}", fontsize=12)
    plt.tight_layout()
    img_file = os.path.join(output_folder, f"table_{condition.replace(' ', '_')}.png")
    plt.savefig(img_file, dpi=300)
    plt.close()
    print(f"Saved table image: {img_file}")

# ------------------ Generating Bar Graphs for metrics ------------------
metrics_to_plot = {
    "Total_Time(s)": "Download Time (s)",
    "Latency(s)": "Latency (s)",
    "Download_MB": "Download Size (MB)",
    "Throughput_MBps": "Throughput (MB/s)"
}

for metric, ylabel in metrics_to_plot.items():
    pivot = df_trials.pivot_table(index="Condition", columns="HTTP", values=metric, aggfunc="mean")
    pivot = pivot[["HTTP1", "HTTP2", "HTTP3"]]
    pivot.plot(kind="bar", figsize=(8,5))
    plt.ylabel(ylabel)
    plt.title(f"HTTP Performance Comparison - {ylabel}")
    plt.xticks(rotation=45)
    plt.tight_layout()
    graph_file = os.path.join(output_folder, f"{metric.replace('/', '_per_')}.png")
    plt.savefig(graph_file)
    plt.close()
    print(f"Saved graph: {graph_file}")
