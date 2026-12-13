"""Build the reliability figures from docs/reliability_samples.csv."""
import csv
from pathlib import Path
from statistics import mean

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.ticker import FuncFormatter

DOCS = Path(__file__).resolve().parents[1] / "docs"
GRAPHS = DOCS / "graphs"
MODES = ["baseline", "loss_5", "loss_10", "loss_20", "delay_100_loss_5", "jitter_loss_10"]


def read_series():
    data = {name: [] for name in MODES}
    with (DOCS / "reliability_samples.csv").open(encoding="utf-8-sig", newline="") as stream:
        for row in csv.DictReader(stream, delimiter=";"):
            data[row["experiment_id"]].append(row)
    for name, rows in data.items():
        if len(rows) < 50 or len({r["sequence"] for r in rows}) != len(rows):
            raise ValueError(f"Проверь число и номера команд: {name}")
    return data


def metrics(rows):
    ok = [r for r in rows if r["status"] == "confirmed"]
    attempts = [int(r["attempts"]) for r in rows]
    if any(r["status"] not in {"confirmed", "failed"} for r in rows):
        raise ValueError("Неизвестный статус")
    first = sum(int(r["attempts"]) == 1 for r in ok)
    return (len(rows), first, len(rows)-len(ok), sum(attempts)-len(rows), mean(attempts),
            mean(float(r["rto_before_ms"]) for r in rows),
            mean(float(r["time_to_ack_ms"]) for r in ok) if ok else float("nan"),
            float(rows[-1]["rto_after_ms"]))


def draw(data):
    GRAPHS.mkdir(exist_ok=True)
    plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 11,
                         "axes.spines.top": False, "axes.spines.right": False})
    fig, ax = plt.subplots(figsize=(7.4, 4.1), layout="constrained")
    losses = [0, 5, 10, 20]
    averages = [metrics(data[name])[4] for name in MODES[:4]]
    ax.plot(losses, averages, "o-", color="#176881", linewidth=2)
    for x, y in zip(losses, averages):
        ax.annotate(f"{y:.2f}".replace(".", ","), (x, y), xytext=(0, 9),
                    textcoords="offset points", ha="center")
    ax.set(xticks=losses, xlabel="Заданная вероятность потери команды, %",
           ylabel="Среднее число попыток на команду")
    ax.margins(x=.08, y=.24)
    ax.yaxis.set_major_formatter(FuncFormatter(lambda y, _: f"{y:.2f}".replace(".", ",")))
    ax.grid(axis="y", alpha=.24)
    fig.savefig(GRAPHS / "attempts_vs_loss.png", dpi=220)
    plt.close(fig)

    rows = data["jitter_loss_10"]
    times = [float(rows[0]["sent_at_ms"])/1000]
    estimates = [float(rows[0]["rto_before_ms"])]
    retry_times, retry_rtos = [], []
    for r in rows:
        if r["status"] != "confirmed":
            continue
        t = (float(r["sent_at_ms"]) + float(r["time_to_ack_ms"])) / 1000
        estimate = float(r["rto_after_ms"])
        times.append(t)
        estimates.append(estimate)
        if int(r["attempts"]) > 1:
            retry_times.append(t)
            retry_rtos.append(estimate)
    fig, ax = plt.subplots(figsize=(7.4, 4.1), layout="constrained")
    ax.step(times, estimates, where="post", color="#176881", linewidth=1.8, label="Текущий RTO")
    if retry_times:
        ax.scatter(retry_times, retry_rtos, s=45, marker="D", color="#aa5325",
                   label="ACK после повторной отправки", zorder=3)
    ax.set(xlabel="Время от начала серии, с", ylabel="RTO, мс")
    ax.grid(axis="y", alpha=.24)
    ax.legend(frameon=False)
    fig.savefig(GRAPHS / "rto_jitter.png", dpi=220)
    plt.close(fig)


if __name__ == "__main__":
    series = read_series()
    draw(series)
    for name, rows in series.items():
        print(name, *[round(v, 3) for v in metrics(rows)])
