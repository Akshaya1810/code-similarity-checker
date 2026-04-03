const OUTPUT_BASE = "../output/";
const UPLOAD_BASE = "../uploads/";

function el(tag, attrs = {}, children = []) {
  const n = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs)) {
    if (k === "class") n.className = v;
    else if (k === "className") n.className = v;
    else if (k === "style") n.setAttribute("style", v);
    else if (k === "text") n.textContent = v;
    else if (k.startsWith("data-")) n.setAttribute(k, v);
    else n[k] = v;
  }
  for (const c of children) n.appendChild(c);
  return n;
}

function escHtml(s) {
  return String(s).replaceAll("&", "&amp;").replaceAll("<", "&lt;").replaceAll(">", "&gt;");
}

async function loadJson(path) {
  const res = await fetch(path, { cache: "no-store" });
  if (!res.ok) return null;
  try {
    // Some backend outputs may exist but be empty/partially written.
    // Read as text first so we can safely ignore empty/invalid JSON.
    const txt = await res.text();
    if (!txt || !txt.trim()) return null;
    return JSON.parse(txt);
  } catch {
    // Backend may create empty/partial JSON during a run; ignore and treat as missing.
    return null;
  }
}

async function loadText(path) {
  const res = await fetch(path, { cache: "no-store" });
  if (!res.ok) return null;
  return await res.text();
}

async function saveTextToUserFile(text, suggestedName) {
  if (!("showSaveFilePicker" in window)) {
    return;
  }

  const handle = await window.showSaveFilePicker({
    suggestedName,
    types: [
      {
        description: "C source file",
        accept: { "text/plain": [".c"] }
      }
    ]
  });

  const writable = await handle.createWritable();
  await writable.write(text);
  await writable.close();
}

async function uploadCodeToServer(text, suggestedName) {
  const res = await fetch("/api/upload", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ name: suggestedName, code: text })
  });
  if (!res.ok) {
    const msg = await res.text().catch(() => "");
    throw new Error(msg || `Upload failed: ${res.status}`);
  }
  return await res.json().catch(() => ({}));
}

function applyTheme(theme) {
  document.documentElement.dataset.theme = theme;
  try {
    localStorage.setItem("theme", theme);
  } catch {}
}

function setThemeFromStorage() {
  let theme = "dark";
  try {
    const t = localStorage.getItem("theme");
    if (t === "light" || t === "dark") theme = t;
  } catch {}
  applyTheme(theme);
}

function parseNodeName(name) {
  const s = String(name || "");
  const idx = s.indexOf(":");
  if (idx === -1) return { type: s, value: "" };
  return { type: s.slice(0, idx), value: s.slice(idx + 1) };
}

function valueOnlyFrom(node) {
  if (!node) return "";
  const { type, value } = parseNodeName(node.name);
  if (type === "VAR" || type === "CONST") return value;
  return value || "";
}

function formatAstLabel(node) {
  if (!node) return "null";
  const { type, value } = parseNodeName(node.name);
  switch (type) {
    case "FUNC":
      return `FUNC(${value})`;
    case "DECL":
      return `DECL(${value})`;
    case "VAR":
      return `VAR(${value})`;
    case "CONST":
      return `CONST(${value})`;
    case "ASSIGN":
      // In the example you want `ASSIGN` without showing `=`.
      return "ASSIGN";
    case "RETURN":
      return "RETURN";
    case "BRANCH":
      return "BRANCH";
    case "IFELSE":
      return "IFELSE";
    case "WHILE":
      return "WHILE";
    case "CALL":
      return `CALL(${value})`;
    case "CMP": {
      if (value === ">") return "GT";
      if (value === "<") return "LT";
      if (value === ">=") return "GE";
      if (value === "<=") return "LE";
      if (value === "==") return "EQ";
      if (value === "!=") return "NE";
      return `CMP(${value})`;
    }
    case "BINOP": {
      if (value === "+") return "ADD";
      if (value === "-") return "SUB";
      if (value === "*") return "MUL";
      if (value === "/") return "DIV";
      return `BINOP(${value})`;
    }
    default:
      return value ? `${type}(${value})` : type;
  }
}

function expandSiblings(node) {
  const out = [];
  let cur = node;
  while (cur) {
    out.push(cur);
    cur = cur.next;
  }
  return out;
}

function expandNextChain(node) {
  const out = [];
  let cur = node;
  while (cur) {
    out.push(cur);
    cur = cur.next;
  }
  return out;
}

function expandChildrenList(children) {
  if (!Array.isArray(children)) return [];
  const out = [];
  for (const ch of children) out.push(...expandNextChain(ch));
  return out;
}

function tokenizeC(code) {
  const tokens = [];
  let i = 0;
  const len = code.length;

  function push(type, value) {
    tokens.push({ type, value });
  }

  while (i < len) {
    const c = code[i];

    // whitespace
    if (c === " " || c === "\t" || c === "\r" || c === "\n") {
      i++;
      continue;
    }

    // line comment
    if (c === "/" && code[i + 1] === "/") {
      while (i < len && code[i] !== "\n") i++;
      continue;
    }

    // block comment
    if (c === "/" && code[i + 1] === "*") {
      i += 2;
      while (i < len && !(code[i] === "*" && code[i + 1] === "/")) i++;
      i += 2;
      continue;
    }

    // multi-char operators
    const two = code.slice(i, i + 2);
    if (two === ">=" || two === "<=" || two === "==" || two === "!=") {
      push("OP", two);
      i += 2;
      continue;
    }

    // single-char ops / punct
    if (c === "+" || c === "-" || c === "*" || c === "/" || c === ">" || c === "<" || c === "=") {
      push("OP", c);
      i++;
      continue;
    }

    if (c === "{" || c === "}" || c === "(" || c === ")" || c === ";" || c === ",") {
      push("PUNC", c);
      i++;
      continue;
    }

    // number
    if (c >= "0" && c <= "9") {
      let j = i + 1;
      while (j < len && code[j] >= "0" && code[j] <= "9") j++;
      push("NUMBER", code.slice(i, j));
      i = j;
      continue;
    }

    // identifier / keyword
    if ((c >= "a" && c <= "z") || (c >= "A" && c <= "Z") || c === "_") {
      let j = i + 1;
      while (j < len) {
        const cj = code[j];
        if ((cj >= "a" && cj <= "z") || (cj >= "A" && cj <= "Z") || (cj >= "0" && cj <= "9") || cj === "_") j++;
        else break;
      }
      const word = code.slice(i, j);
      if (word === "int") push("KW", "int");
      else if (word === "if") push("KW", "if");
      else if (word === "else") push("KW", "else");
      else if (word === "while") push("KW", "while");
      else if (word === "return") push("KW", "return");
      else push("ID", word);
      i = j;
      continue;
    }

    // unknown char: skip
    i++;
  }

  tokens.push({ type: "EOF" });
  return tokens;
}

function buildAstFromC(code) {
  try {
    const tokens = tokenizeC(code);
    let pos = 0;

    const peek = () => tokens[pos];
    const consume = (type, value) => {
      const t = peek();
      if (!t || t.type !== type) throw new Error(`Expected ${type}`);
      if (value !== undefined && t.value !== value) throw new Error(`Expected ${value}`);
      pos++;
      return t;
    };

    const node = (type, value = "", children) => {
      const n = { name: `${type}:${value}` };
      if (children && children.length) n.children = children;
      return n;
    };

    const varNode = (id) => node("VAR", id);
    const constNode = (num) => node("CONST", num);
    const declNode = (id) => node("DECL", id);

    const chainLast = (h) => {
      let cur = h;
      while (cur && cur.next) cur = cur.next;
      return cur;
    };

    const chainAppend = (head, stmt) => {
      if (!head) return stmt;
      const last = chainLast(head);
      if (last) last.next = stmt;
      return head;
    };

    function parseAtom() {
      const t = peek();
      if (t.type === "NUMBER") {
        consume("NUMBER");
        return constNode(t.value);
      }
      if (t.type === "ID") {
        consume("ID");
        return varNode(t.value);
      }
      if (t.type === "PUNC" && t.value === "(") {
        consume("PUNC", "(");
        const e = parseExpr();
        consume("PUNC", ")");
        return e;
      }
      throw new Error("Bad atom");
    }

    function parseMulDiv() {
      let left = parseAtom();
      while (peek().type === "OP" && (peek().value === "*" || peek().value === "/")) {
        const op = consume("OP").value;
        const right = parseAtom();
        left = node("BINOP", op, [left, right]);
      }
      return left;
    }

    function parseAddSub() {
      let left = parseMulDiv();
      while (peek().type === "OP" && (peek().value === "+" || peek().value === "-")) {
        const op = consume("OP").value;
        const right = parseMulDiv();
        left = node("BINOP", op, [left, right]);
      }
      return left;
    }

    function parseComparison() {
      let left = parseAddSub();
      const cmpOps = new Set([">", "<", ">=", "<=", "==", "!="]);
      while (peek().type === "OP" && cmpOps.has(peek().value)) {
        const op = consume("OP").value;
        const right = parseAddSub();
        left = node("CMP", op, [left, right]);
      }
      return left;
    }

    function parseExpr() {
      return parseComparison();
    }

    function parseStmtListUntil(endPunc) {
      let head = null;
      while (true) {
        const t = peek();
        if (t.type === "EOF") break;
        if (t.type === "PUNC" && t.value === endPunc) break;
        const sHead = parseStmt();
        if (sHead) head = chainAppend(head, sHead);
      }
      return head;
    }

    function parseBlock() {
      consume("PUNC", "{");
      const head = parseStmtListUntil("}");
      consume("PUNC", "}");
      return head;
    }

    function parseIfElse() {
      consume("KW", "if");
      consume("PUNC", "(");
      const cond = parseExpr();
      consume("PUNC", ")");
      const thenHead = parseStmt();
      if (peek().type === "KW" && peek().value === "else") {
        consume("KW", "else");
        const elseHead = parseStmt();
        const branch = node("BRANCH", "", [thenHead, elseHead].filter(Boolean));
        return node("IFELSE", "", [cond, branch].filter(Boolean));
      }
      // If no else: treat as IF with only then branch.
      const thenBranch = node("BRANCH", "", [thenHead].filter(Boolean));
      return node("IF", "", [cond, thenBranch].filter(Boolean));
    }

    function parseStmt() {
      const t = peek();
      if (t.type === "KW" && t.value === "int") {
        consume("KW", "int");
        const id = consume("ID").value;
        consume("PUNC", ";");
        return declNode(id);
      }

      if (t.type === "ID") {
        const id = consume("ID").value;
        consume("OP", "=");
        const rhs = parseExpr();
        consume("PUNC", ";");
        return node("ASSIGN", "=", [varNode(id), rhs]);
      }

      if (t.type === "KW" && t.value === "if") return parseIfElse();

      if (t.type === "KW" && t.value === "while") {
        consume("KW", "while");
        consume("PUNC", "(");
        const cond = parseExpr();
        consume("PUNC", ")");
        const bodyHead = parseStmt();
        return node("WHILE", "", [cond, bodyHead].filter(Boolean));
      }

      if (t.type === "KW" && t.value === "return") {
        consume("KW", "return");
        const e = parseExpr();
        consume("PUNC", ";");
        return node("RETURN", "", [e]);
      }

      if (t.type === "PUNC" && t.value === "{") {
        // Blocks are statement lists in this grammar (flattening).
        return parseBlock();
      }

      throw new Error("Unknown statement");
    }

    // program: `int main() { ... }`
    consume("KW", "int");
    const fn = consume("ID").value;
    consume("PUNC", "(");
    // Skip function parameter list (if any).
    // Examples we need:
    //   int max(int a, int b) { ... }
    //   int maximum(int x, int y) { ... }
    // We only care about the function body for AST visualization.
    while (peek().type !== "PUNC" || peek().value !== ")") {
      if (peek().type === "EOF") throw new Error("Unterminated parameter list");
      pos++;
    }
    consume("PUNC", ")");
    const bodyHead = parseBlock();

    return node("FUNC", fn, bodyHead ? [bodyHead] : []);
  } catch {
    return null;
  }
}

function renderNodeHeader(node) {
  // Keep structure explicit (no folding) so it matches the tree style the user shared.
  return { label: formatAstLabel(node), skipChildren: false };
}

function renderTreeNodes(nodes, prefix, lines) {
  for (let i = 0; i < nodes.length; i++) {
    const node = nodes[i];
    const isLast = i === nodes.length - 1;
    const connector = isLast ? "└── " : "├── ";
    const { label, skipChildren } = renderNodeHeader(node);
    lines.push(prefix + connector + label);

    if (skipChildren) continue;

    const kids = expandChildrenList(node?.children);
    if (kids.length) {
      const childPrefix = prefix + (isLast ? "    " : "│   ");
      renderTreeNodes(kids, childPrefix, lines);
    }
  }
}

function renderAST(ast, container) {
  container.innerHTML = "";
  if (!ast) {
    container.innerHTML = `<div class="muted">AST not available (parse failed)</div>`;
    return;
  }

  const rootHeader = renderNodeHeader(ast);
  const lines = [rootHeader.label];
  const rootKids = expandChildrenList(ast.children);
  if (rootKids.length) renderTreeNodes(rootKids, "", lines);

  const pre = document.createElement("pre");
  pre.className = "astTree";
  pre.textContent = lines.join("\n");
  container.appendChild(pre);
}

function scoreToState(score) {
  if (score >= 0.98) return "1";
  if (score >= 0.69) return "0.7";
  return "0";
}

function renderCodeHeatmap({ lines1, lines2, scores1, scores2, bestJ1, bestI2, lcsPairs }, codeAEl, codeBEl) {
  codeAEl.innerHTML = "";
  codeBEl.innerHTML = "";

  const linesA = lines1 || [];
  const linesB = lines2 || [];

  const leftNodes = new Array(linesA.length);
  const rightNodes = new Array(linesB.length);

  for (let i = 0; i < linesA.length; i++) {
    const score = scores1?.[i] ?? 0;
    const state = scoreToState(score);
    const ln = el("div", { class: "codeLine", "data-score": state });
    ln.textContent = linesA[i];
    ln.addEventListener("mouseenter", () => {
      const j = bestJ1?.[i] ?? -1;
      if (j >= 0 && rightNodes[j]) {
        rightNodes[j].classList.add("isMatched");
      }
      ln.classList.add("isMatched");
    });
    ln.addEventListener("mouseleave", () => {
      const j = bestJ1?.[i] ?? -1;
      if (j >= 0 && rightNodes[j]) rightNodes[j].classList.remove("isMatched");
      ln.classList.remove("isMatched");
    });
    leftNodes[i] = ln;
    codeAEl.appendChild(ln);
  }

  for (let j = 0; j < linesB.length; j++) {
    const score = scores2?.[j] ?? 0;
    const state = scoreToState(score);
    const ln = el("div", { class: "codeLine", "data-score": state });
    ln.textContent = linesB[j];
    ln.addEventListener("mouseenter", () => {
      const i = bestI2?.[j] ?? -1;
      if (i >= 0 && leftNodes[i]) {
        leftNodes[i].classList.add("isMatched");
      }
      ln.classList.add("isMatched");
    });
    ln.addEventListener("mouseleave", () => {
      const i = bestI2?.[j] ?? -1;
      if (i >= 0 && leftNodes[i]) leftNodes[i].classList.remove("isMatched");
      ln.classList.remove("isMatched");
    });
    rightNodes[j] = ln;
    codeBEl.appendChild(ln);
  }

  if (lcsPairs && Array.isArray(lcsPairs) && lcsPairs.length) {
    // No-op: scoring is already applied. We keep this hook for future UI.
  }
}

function renderBatchMatrix(matrixJson, filesJson, container) {
  container.innerHTML = "";
  if (!Array.isArray(matrixJson) || !filesJson) {
    container.textContent = "No batch matrix found.";
    return;
  }
  const n = filesJson.length;
  const m = matrixJson.length;
  const rows = Math.min(n, m);

  const table = el("table");
  const headRow = el("tr");
  headRow.appendChild(el("td", { text: "" }));
  for (let j = 0; j < rows; j++) headRow.appendChild(el("td", { text: filesJson[j] || String(j) }));
  table.appendChild(headRow);

  for (let i = 0; i < rows; i++) {
    const tr = el("tr");
    tr.appendChild(el("td", { text: filesJson[i] || String(i) }));
    for (let j = 0; j < rows; j++) {
      const v = matrixJson?.[i]?.[j] ?? 0;
      const td = el("td", { text: v.toFixed(2), class: "" });
      if (v >= 0.85) td.classList.add("cellHigh");
      else if (v >= 0.55) td.classList.add("cellMid");
      else td.classList.add("cellLow");
      tr.appendChild(td);
    }
    table.appendChild(tr);
  }
  container.appendChild(table);
}

async function main() {
  setThemeFromStorage();

  const themeToggle = document.getElementById("themeToggle");
  if (themeToggle) {
    themeToggle.addEventListener("click", () => {
      const cur = document.documentElement.dataset.theme === "light" ? "light" : "dark";
      applyTheme(cur === "light" ? "dark" : "light");
    });
  }

  // Event delegation makes button clicks reliable even if rendering fails.
  document.addEventListener("click", async (e) => {
    try {
      // Avoid relying only on `closest()` (some environments may not support it).
      let node = e.target;
      while (node) {
        if (node.tagName === "BUTTON") break;
        node = node.parentElement;
      }
      const btn = node && node.tagName === "BUTTON" ? node : null;
      if (!btn || !btn.id) return;

      if (btn.id === "saveA") {
        const ta = document.getElementById("inputA");
        if (ta) {
          await uploadCodeToServer(ta.value, "code1.c");
          await saveTextToUserFile(ta.value, "code1.c").catch(() => {});
        }
        return;
      }

      if (btn.id === "saveB") {
        const tb = document.getElementById("inputB");
        if (tb) {
          await uploadCodeToServer(tb.value, "code2.c");
          await saveTextToUserFile(tb.value, "code2.c").catch(() => {});
        }
        return;
      }

      if (btn.id === "loadInputs") {
        await loadInputs();
        return;
      }

      if (btn.id === "refreshBtn") {
        await renderOutputs();
        return;
      }

      if (btn.id === "runBtn") {
        if (btn.disabled) return;
        btn.disabled = true;
        btn.textContent = "Running...";

        const controller = new AbortController();
        const t = setTimeout(() => controller.abort(), 60000);
        try {
          const a = document.getElementById("inputA");
          const b = document.getElementById("inputB");
          if (!a || !b) throw new Error("Missing input boxes.");

          const res = await fetch("/api/run", {
            method: "POST",
            headers: { "Content-Type": "application/json" },
            body: JSON.stringify({ code1: a.value, code2: b.value }),
            signal: controller.signal
          });
          if (!res.ok) throw new Error(`Server error: ${res.status}`);
          await renderOutputs(); // re-read JSON files
        } catch (err) {
          const msg =
            err?.name === "AbortError"
              ? "Run timed out (backend took too long)."
              : (err?.message || err);
          alert("Run failed: " + msg);
          console.error(err);
        } finally {
          clearTimeout(t);
          btn.disabled = false;
          btn.textContent = "Run comparison";
        }
      }
    } catch (err) {
      console.error("[UI] click handler failed:", err);
    }
  });

  const resultBox = document.getElementById("resultBox");
  const ast1El = document.getElementById("ast1");
  const ast2El = document.getElementById("ast2");
  const codeAEl = document.getElementById("codeA");
  const codeBEl = document.getElementById("codeB");
  const batchBox = document.getElementById("batchBox");
  const matrixHeatmap = document.getElementById("matrixHeatmap");

  const inputAEl = document.getElementById("inputA");
  const inputBEl = document.getElementById("inputB");
  const saveABtn = document.getElementById("saveA");
  const saveBBtn = document.getElementById("saveB");
  const loadInputsBtn = document.getElementById("loadInputs");
  const refreshBtn = document.getElementById("refreshBtn");
  const runBtn = document.getElementById("runBtn");

  async function renderOutputs() {
    try {
      if (!resultBox) return;

      const report = await loadJson(`${OUTPUT_BASE}report.json`);
      const heat = await loadJson(`${OUTPUT_BASE}line_heatmap.json`);
      const ast1 = await loadJson(`${OUTPUT_BASE}ast1.json`);
      const ast2 = await loadJson(`${OUTPUT_BASE}ast2.json`);
      const matrixArtifactsEnabled = Boolean(batchBox && matrixHeatmap);
      const matrix = matrixArtifactsEnabled ? await loadJson(`${OUTPUT_BASE}matrix.json`) : null;
      const batchFiles = matrixArtifactsEnabled ? await loadJson(`${OUTPUT_BASE}batch_files.json`) : null;

      if (report) {
        const score = report.similarity ?? 0;
        const cls = report.classification ?? "UNKNOWN";
        const stateColor = cls === "HIGH" ? "var(--bad)" : cls === "MEDIUM" ? "var(--warn)" : "var(--heatLow)";
        resultBox.innerHTML = "";
        resultBox.appendChild(
          el("div", {
            style: `font-size:26px; font-weight:900; margin-bottom:6px; color: ${stateColor};`,
            text: `Similarity: ${Number(score).toFixed(2)}`
          })
        );
        resultBox.appendChild(
          el("div", { class: "muted", text: `Classification: ${cls}` })
        );
      } else {
        resultBox.innerHTML = `<div class="muted">No report.json found. Run the backend checker first.</div>`;
      }

      const ast1Local = buildAstFromC(inputAEl?.value || "");
      const ast2Local = buildAstFromC(inputBEl?.value || "");
      if (ast1El) renderAST(ast1Local || ast1, ast1El);
      if (ast2El) renderAST(ast2Local || ast2, ast2El);

      if (heat && codeAEl && codeBEl) {
        renderCodeHeatmap(heat, codeAEl, codeBEl);
      } else {
        if (codeAEl) codeAEl.innerHTML = "<div class='muted'>No line_heatmap.json found.</div>";
        if (codeBEl) codeBEl.innerHTML = "<div class='muted'>Run a pair comparison to generate heatmap data.</div>";
      }

      if (matrixArtifactsEnabled) {
        if (matrix && Array.isArray(matrix) && batchFiles && Array.isArray(batchFiles)) {
          batchBox.textContent = `Batch matrix: ${batchFiles.length} programs`;
          renderBatchMatrix(matrix, batchFiles, matrixHeatmap);
        } else {
          batchBox.textContent = "No batch matrix found.";
          matrixHeatmap.innerHTML = "";
        }
      }
    } catch (e) {
      console.error(e);
      if (resultBox) {
        resultBox.innerHTML = `<div class="muted">Failed to render results.</div>`;
      }
    }
  }

  async function loadInputs() {
    if (!inputAEl || !inputBEl) return;
    const a = await loadText(`${UPLOAD_BASE}code1.c`);
    const b = await loadText(`${UPLOAD_BASE}code2.c`);
    if (a !== null) inputAEl.value = a;
    if (b !== null) inputBEl.value = b;
  }

  if (inputAEl && inputBEl && resultBox && codeAEl && codeBEl) {
    await loadInputs();
    await renderOutputs();
  } else if (resultBox) {
    resultBox.innerHTML = `<div class="muted">Dashboard error: missing UI elements.</div>`;
  }
}

main().catch((e) => {
  console.error(e);
  const resultBox = document.getElementById("resultBox");
  resultBox.innerHTML = `<div class="muted">Dashboard error: ${String(e?.message || e)}</div>`;
});

