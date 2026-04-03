const http = require("http");
const fs = require("fs");
const path = require("path");
const { spawn } = require("child_process");

const ROOT = __dirname;
const PORT = 3000;

function sendJson(res, status, obj) {
  const body = JSON.stringify(obj);
  res.writeHead(status, {
    "Content-Type": "application/json",
    "Content-Length": Buffer.byteLength(body)
  });
  res.end(body);
}

function serveStatic(req, res) {
  let urlPath = req.url.split("?")[0];
  if (urlPath === "/") urlPath = "/dashboard/index.html";

  // If the request points to a directory (e.g. `/dashboard/`), try `index.html`.
  // Also handle `/dashboard` without trailing slash.
  if (urlPath.endsWith("/")) urlPath = urlPath + "index.html";
  else if (!path.extname(urlPath)) urlPath = urlPath + "/index.html";

  const filePath = path.join(ROOT, urlPath.replace(/^\/+/, ""));
  if (!filePath.startsWith(ROOT)) {
    res.writeHead(403);
    return res.end("Forbidden");
  }

  fs.stat(filePath, (err, stat) => {
    if (err || !stat.isFile()) {
      // The frontend always tries to load batch-matrix artifacts.
      // For normal pair comparisons those files may legitimately not exist.
      if (urlPath === "/output/matrix.json" || urlPath === "/output/batch_files.json") {
        res.writeHead(200, { "Content-Type": "application/json" });
        return res.end("null");
      }
      res.writeHead(404);
      return res.end("Not found");
    }
    const ext = path.extname(filePath);
    const mime =
      ext === ".html"
        ? "text/html"
        : ext === ".css"
        ? "text/css"
        : ext === ".js"
        ? "application/javascript"
        : ext === ".json"
        ? "application/json"
        : "text/plain";

    res.writeHead(200, { "Content-Type": mime });
    fs.createReadStream(filePath).pipe(res);
  });
}

function runCheckerOnce(callback) {
  const backendDir = path.join(ROOT, "backend");
  let exeName;
  if (process.platform === "win32") {
    // Prefer freshly built binary if present.
    exeName = fs.existsSync(path.join(backendDir, "checker_new.exe")) ? "checker_new.exe" : "checker.exe";
  } else {
    exeName = "./checker";
  }
  const command = process.platform === "win32" ? path.join(backendDir, exeName) : exeName;
  const child = spawn(command, [], { cwd: backendDir, shell: process.platform === "win32" });

  let stderrData = "";
  child.stderr.on("data", (chunk) => {
    stderrData += chunk.toString();
  });
  child.stdout.on("data", () => {
    /* ignore normal stdout, frontend uses JSON files */
  });

  child.on("close", (code) => {
    callback(code, stderrData);
  });
}

function handleRun(req, res) {
  let body = "";
  req.on("data", (chunk) => {
    body += chunk.toString();
    if (body.length > 1_000_000) {
      req.destroy();
    }
  });

  req.on("end", () => {
    let payload;
    try {
      payload = JSON.parse(body || "{}");
    } catch {
      return sendJson(res, 400, { error: "Invalid JSON" });
    }

    const code1 = typeof payload.code1 === "string" ? payload.code1 : "";
    const code2 = typeof payload.code2 === "string" ? payload.code2 : "";

    const uploadsDir = path.join(ROOT, "uploads");
    if (!fs.existsSync(uploadsDir)) fs.mkdirSync(uploadsDir, { recursive: true });

    fs.writeFileSync(path.join(uploadsDir, "code1.c"), code1, "utf8");
    fs.writeFileSync(path.join(uploadsDir, "code2.c"), code2, "utf8");

    runCheckerOnce((code, stderrData) => {
      const outputDir = path.join(ROOT, "output");
      const result = {};

      function safeReadJson(name) {
        try {
          const p = path.join(outputDir, name);
          if (!fs.existsSync(p)) return null;
          return JSON.parse(fs.readFileSync(p, "utf8"));
        } catch {
          return null;
        }
      }

      result.report = safeReadJson("report.json");
      result.heat = safeReadJson("line_heatmap.json");
      result.ast1 = safeReadJson("ast1.json");
      result.ast2 = safeReadJson("ast2.json");
      result.matrix = safeReadJson("matrix.json");
      result.batchFiles = safeReadJson("batch_files.json");
      result.exitCode = code;
      result.stderr = stderrData;

      sendJson(res, 200, result);
    });
  });
}

function handleUpload(req, res) {
  let body = "";
  req.on("data", (chunk) => {
    body += chunk.toString();
    if (body.length > 1_000_000) {
      req.destroy();
    }
  });

  req.on("end", () => {
    let payload;
    try {
      payload = JSON.parse(body || "{}");
    } catch {
      return sendJson(res, 400, { error: "Invalid JSON" });
    }

    const name = typeof payload.name === "string" ? payload.name : "";
    const code = typeof payload.code === "string" ? payload.code : "";

    // Only allow expected filenames so users can't write arbitrary files.
    if (name !== "code1.c" && name !== "code2.c") {
      return sendJson(res, 400, { error: "Invalid filename" });
    }

    const uploadsDir = path.join(ROOT, "uploads");
    if (!fs.existsSync(uploadsDir)) fs.mkdirSync(uploadsDir, { recursive: true });

    fs.writeFileSync(path.join(uploadsDir, name), code, "utf8");
    return sendJson(res, 200, { ok: true, wrote: name });
  });
}

const server = http.createServer((req, res) => {
  if (req.method === "POST" && req.url.startsWith("/api/run")) {
    return handleRun(req, res);
  }

  if (req.method === "POST" && req.url.startsWith("/api/upload")) {
    return handleUpload(req, res);
  }

  return serveStatic(req, res);
});

server.listen(PORT, () => {
  console.log(`Server listening on http://localhost:${PORT}/dashboard/`);
});

