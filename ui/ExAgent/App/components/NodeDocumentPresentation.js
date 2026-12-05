.pragma library
// 只投影已知成果协议；未知结构保留原文，排版不改变判定或执行数据。
function format(source, tr) {
    let value;
    try { value = JSON.parse(source); } catch (error) { return source; }
    if (!value || typeof value !== "object" || Array.isArray(value)) return source;
    const keys = Object.keys(value);
    if (value.version === 1 && typeof value.summary === "string"
            && [1,2].includes(value.decision)
            && keys.every(k => ["version","decision","score","summary"].includes(k))
            && (!keys.includes("score") || Number.isInteger(value.score) && value.score >= 0 && value.score <= 100)) {
        const sections = ["## " + tr("结论"), tr(value.decision === 1 ? "通过" : "需返工")];
        if (typeof value.score === "number") sections.push("**" + tr("评分") + "：" + value.score + " / 100**");
        sections.push("## " + tr("正文"), value.summary);
        return sections.join("\n\n");
    }
    if (value.version === 1 && Array.isArray(value.tasks)
            && value.tasks.length >= 1 && value.tasks.length <= 12
            && keys.every(k => ["version","tasks"].includes(k))
            && value.tasks.every(t => t && typeof t.title === "string" && typeof t.prompt === "string"
                && typeof t.key === "string" && /^[A-Za-z][A-Za-z0-9_-]{0,31}$/.test(t.key) && Array.isArray(t.dependencies)
                && t.dependencies.every(d => typeof d === "string" && /^[A-Za-z][A-Za-z0-9_-]{0,31}$/.test(d))
                && Object.keys(t).every(k => ["key","title","prompt","dependencies"].includes(k)))) {
        return value.tasks.map((task,index) => "## " + (index+1) + ". " + task.title.replace(/[\r\n]/g," ")
            + "\n\n" + tr("任务标识") + "：`" + task.key + "`"
            + "\n\n" + tr("前置任务") + "：" + (task.dependencies.length ? task.dependencies.join(", ") : tr("无"))
            + "\n\n" + task.prompt).join("\n\n---\n\n");
    }
    return source;
}
