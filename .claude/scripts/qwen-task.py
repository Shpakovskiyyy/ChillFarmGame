"""Runs a coding task on the local Qwen model: plan, draft, then build and test until it passes.
The model runs on Strata (Q3_K build, started and stopped by this script); QWEN_SERVER=llama uses llama-server (shipped
with Ollama) instead, and so does a Strata that cannot start. QWEN_BACKEND=ollama, or a llama-server that cannot start,
uses the Ollama server.

    python .claude/scripts/qwen-task.py plan  QWEN-002           writes PLAN.md (and the acceptance spec), then stops
    python .claude/scripts/qwen-task.py build QWEN-002 [ID...]   drafts, builds, tests and fixes; several IDs run in turn
    python .claude/scripts/qwen-task.py queue                    builds every approved task, then plans the new ones,
                                                                 until none are left
    python .claude/scripts/qwen-task.py queue --watch            the same, then looks again every 10 minutes
With TRELLO_API_KEY and TRELLO_TOKEN set, the queue takes cards from the board's "Qwen:" lists (qwen_trello.py).
    python .claude/scripts/qwen-task.py status                   one line per task, and whether a run is going
    python .claude/scripts/qwen-task.py fix   QWEN-002 "notes"    a correction round from a reviewer, then the checks again
    python .claude/scripts/qwen-task.py apply QWEN-002           copies a passed task into the project, after review;
                                                                 refuses if a file changed since the task started
Only one run at a time. Besides the task's own spec, the checks run the specs that include a header it changed, and a
passed task gets a second Qwen session that lists gaps in RESULT.md.
A task is approved for the queue by an empty file .claude/handoff/<ID>/APPROVED.
    add --shutdown to turn the PC off after the last task (5 minutes' notice; 'shutdown /a' cancels)

For night runs: the model pauses around the nightly build and while Jenkins is building, the PC is kept awake,
and a session that fills its context writes notes and carries on in a fresh one. When it is stuck the model may ask
Claude (read-only, a few times per task: '- max_consults:'), which spends the Claude plan's limits.

Task: .claude/handoff/<ID>/TASK.md (template .claude/qwen/TASK.template.md). Files and RESULT.md: Art/Generated/<ID>/.
Logs: W:/ClaudeTemp/qwen/<ID>/. The model reads Source/, Docs/ and the engine's headers, and writes only into the sandbox; the build and
the spec run in a copy of the project. Close the Unreal editor first.
"""
import atexit
import ctypes
import datetime
import difflib
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

sys.dont_write_bytecode = True  # no __pycache__ in the project
sys.path.insert(0, str(Path(__file__).resolve().parent))
import qwen_trello  # noqa: E402

REPO = Path(__file__).resolve().parents[2]
MIRROR = Path(os.environ.get("QWEN_MIRROR", r"W:\ClaudeTemp\qwenbuild"))
LOGS = Path(r"W:\ClaudeTemp\qwen")
ENGINE = Path(r"W:\Binary Unreal Engine\UE_5.8\Engine")
OLLAMA = "http://localhost:11434"
MODEL = "qwen4:35b-a3b"
CONTEXT = 65536
# The model runs on llama-server (about 1.7x faster than Ollama on this PC: the busiest MoE experts are cached in VRAM).
# QWEN_BACKEND=ollama forces the old path, and a llama-server that will not start or answer falls back to it.
BACKEND = os.environ.get("QWEN_BACKEND", "llama")
NO_SPECS = os.environ.get("QWEN_NO_SPECS") == "1"  # checks then only build both targets
MODELS = Path(os.environ.get("OLLAMA_MODELS", r"W:\Ollama Models"))
MODEL_MANIFEST = ("registry.ollama.ai", "library", "qwen4", "35b-a3b")
LLAMA_DIR = Path(os.environ.get("LOCALAPPDATA", "")) / "Programs" / "Ollama" / "lib" / "ollama"  # ships with Ollama
LLAMA_PORT = 8089
LLAMA = f"http://127.0.0.1:{LLAMA_PORT}"
LLAMA_START_SECONDS = 600  # reading 36 GB from disk
# All experts stay in RAM and a 3000 MiB cache of the busiest ones sits in VRAM (4000 left too little room for the 64k
# context and slowed everything); batches of 2048 make reading the prompt about twice as fast.
LLAMA_ARGS = ["-c", str(CONTEXT), "-np", "1", "-ngl", "99", "-ncmoe", "99", "--moe-cache-mib", "3000",
              "--moe-cache-cpu-share", "0.5", "-ub", "2048", "-b", "2048"]
# Strata (W:\Dev\Strata, not on PATH) serves the same OpenAI-style API on the same port. Its ISTA Q3_K build passed 19 of
# 20 hidden-test tasks (llama-server 20) at 2.5x the speed per task, 2026-12-21. A Strata that will not start falls
# back to llama-server for the rest of the run.
SERVER = os.environ.get("QWEN_SERVER", "strata")
STRATA = Path(r"W:\Dev\Strata\terminal\current\bin\strata.cmd")
STRATA_ENV = {**os.environ, "STRATA_DATA_DIR": r"W:\Dev\Strata", "STRATA_UPDATE_CHECK": "0"}
STRATA_ARGS = ["launch", "--family", "qwen4-35b-a3b", "--model", os.environ.get("QWEN_STRATA_MODEL", "GSQ-RCO-Q3_K"),
               "--context", "64k", "--vision", "off", "--parallel", "1", "--mtp", "auto", "--data-dir", r"W:\Dev\Strata",
               "--access", "local", "--port", str(LLAMA_PORT), "--yes", "--no-tui"]
# The chat template knows only these three levels; medium is the nearest to high, which is the template's own default.
REASONING = {"low": "low", "medium": "high", "high": "high", "xhigh": "xhigh", "max": "xhigh"}
SAMPLING = {"temperature": 1, "top_k": 20, "top_p": 0.95, "min_p": 0}  # the model's own settings in Ollama
MAX_TURNS = 120
CLAUDE = ["claude", "-p", "--model", "claude-sonnet-5-5", "--effort", "medium", "--tools", "Read,Grep,Glob",
          "--allowedTools", "Read,Grep,Glob", "--safe-mode", "--strict-mcp-config", "--no-session-persistence"]
COMPACT_AT = 0.65  # of CONTEXT; the rest is room for one more turn of file reads and for the notes
JENKINS_BUILDS = Path(r"C:\ProgramData\Jenkins\.jenkins\jobs\ChillFarmGame\builds")
QUIET = (datetime.time(3, 5), datetime.time(3, 35))  # the nightly starts at 03:30; a long reply must end before it
READABLE = ("Source", "Docs")
CODE = {".h", ".cpp", ".cs", ".md"}
ENGINE_READABLE = ("Source/Runtime", "Plugins")  # under Engine/, headers only
HEADERS = {".h", ".inl"}
EFFORTS = ("low", "medium", "high", "xhigh", "max")


def inside(path, root):
    return path == root or root in path.parents


class Task:
    def __init__(self, task_id):
        if not re.fullmatch(r"[A-Za-z0-9_-]+", task_id):
            raise SystemExit(f"bad task id: {task_id}")
        self.id = task_id
        file = REPO / ".claude" / "handoff" / task_id / "TASK.md"
        if not file.is_file():
            raise SystemExit(f"no task file: {file}")
        self.text = file.read_text(encoding="utf-8-sig")
        config = {}
        for key, value in re.findall(r"^- (\w+):[ \t]*(\S+)", self.text, re.M):
            config.setdefault(key, value)
        self.spec = config.get("spec", "")
        if not re.fullmatch(r"[\w.+]+", self.spec):
            raise SystemExit("TASK.md needs '- spec: <name>'")
        locked = config.get("acceptance_spec", "none")
        self.locked = "" if locked == "none" else locked
        self.plan_first = config.get("plan_first", "yes") != "no"
        self.max_rounds = int(config.get("max_rounds", 6))
        self.max_hours = float(config.get("max_hours", 4))
        self.deadline = 0.0
        self.max_consults = int(config.get("max_consults", 3))
        self.consults = []
        self.notes = ""
        self.effort = config.get("effort", "medium")
        self.fix_effort = config.get("fix_effort", "low")
        self.max_effort = config.get("max_effort", "high")
        for level in (self.effort, self.fix_effort, self.max_effort):
            if level not in EFFORTS:
                raise SystemExit(f"unknown effort '{level}': use one of {', '.join(EFFORTS)}")
        self.sandbox = (REPO / "Art" / "Generated" / task_id).resolve()
        self.logs = LOGS / task_id
        self.sandbox.mkdir(parents=True, exist_ok=True)
        self.logs.mkdir(parents=True, exist_ok=True)

    def log(self, text):
        line = time.strftime("%H:%M:%S ") + text
        print(line, flush=True)
        with open(self.logs / "run.log", "a", encoding="utf-8") as out:
            out.write(line + "\n")

    def sources(self):
        return sorted(p for p in (self.sandbox / "Source").rglob("*") if p.is_file())

    def name(self, path):
        return path.relative_to(self.sandbox).as_posix()

    def intro(self):
        parts = [(REPO / ".claude" / "qwen" / name).read_text(encoding="utf-8") for name in ("PROJECT.md", "RULES.md")]
        parts.append(self.text)
        plan = self.sandbox / "PLAN.md"
        if plan.is_file():
            parts.append("# Approved plan: follow it\n\n" + plan.read_text(encoding="utf-8"))
        return "\n\n".join(parts)


# ---------------------------------------------------------------- sharing the PC with CI

def ci_busy(now=None):
    """Why the PC belongs to CI right now, or an empty string."""
    now = now or datetime.datetime.now()
    if QUIET[0] <= now.time() < QUIET[1]:
        return "the nightly build is due"
    numbered = [p for p in JENKINS_BUILDS.glob("*") if p.name.isdigit()]
    if not numbered:
        return ""
    log = max(numbered, key=lambda p: int(p.name)) / "log"
    try:
        # A log nobody has written to for hours belongs to a build that was cut off.
        if now.timestamp() - log.stat().st_mtime > 4 * 3600:
            return ""
        finished = re.search(r"^Finished: \w+", log.read_text(encoding="utf-8", errors="replace"), re.M)
    except OSError:
        return ""
    return "" if finished else f"Jenkins build {log.parent.name} is running"


def wait_for_ci(task):
    """Frees the memory and waits while CI needs the PC; the wait does not count against the task's time."""
    reason = ci_busy()
    if not reason:
        return
    task.log(f"paused: {reason}")
    unload()
    started = time.time()
    while ci_busy():
        time.sleep(60)
    task.deadline += time.time() - started
    task.log("resumed")


# ---------------------------------------------------------------- the model

def post(path, body, timeout, attempts=5):
    request = urllib.request.Request(OLLAMA + path, json.dumps(body).encode(), {"Content-Type": "application/json"})
    for attempt in range(1, attempts + 1):
        try:
            with urllib.request.urlopen(request, timeout=timeout) as response:
                return json.load(response)
        except OSError as error:  # the model server crashed, restarted or went away
            if attempt == attempts or getattr(error, "code", 500) < 500:
                raise
            print(f"model server: {error}; trying again in a minute", flush=True)
            start_ollama()
            time.sleep(60)


def start_ollama():
    try:
        urllib.request.urlopen(OLLAMA + "/api/version", timeout=5)
    except OSError:
        try:
            # The Ollama app keeps the model folder in its own settings, which a bare `ollama serve` does not read.
            env = {"OLLAMA_MODELS": r"W:\Ollama Models", **os.environ}
            subprocess.Popen(["ollama", "serve"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            time.sleep(15)
        except OSError:
            pass


llama_process = None
strata_model = None  # the model id Strata serves; set while this run has it started


def model_file():
    """The model's GGUF inside Ollama's folder: the manifest names the blob."""
    manifest = json.loads(MODELS.joinpath("manifests", *MODEL_MANIFEST).read_text(encoding="utf-8"))
    layer = next(l for l in manifest["layers"] if l["mediaType"].endswith(".image.model"))
    return MODELS / "blobs" / layer["digest"].replace(":", "-")


def llama_ready():
    try:
        if SERVER == "strata":
            with urllib.request.urlopen(LLAMA + "/v1/models", timeout=5) as response:
                return bool(json.load(response)["data"])
        with urllib.request.urlopen(LLAMA + "/health", timeout=5) as response:
            return json.load(response).get("status") == "ok"
    except (OSError, ValueError, KeyError):
        return False


def strata(*args, timeout=120):
    """One Strata command; its output goes to a file, since the server it launches would hold a pipe open."""
    LOGS.mkdir(parents=True, exist_ok=True)
    with open(LOGS / "strata.log", "a", encoding="utf-8") as log:
        return subprocess.run(["cmd", "/c", str(STRATA), *args], env=STRATA_ENV, stdin=subprocess.DEVNULL, stdout=log,
                              stderr=subprocess.STDOUT, timeout=timeout, creationflags=subprocess.CREATE_NO_WINDOW).returncode


def start_strata():
    """True when Strata answers; `launch` returns once the model is loaded."""
    global strata_model
    print("starting Strata (the model takes a minute or two to load)", flush=True)
    try:
        if not STRATA.is_file():
            raise OSError(f"missing {STRATA}")
        code = strata(*STRATA_ARGS, timeout=LLAMA_START_SECONDS)
        deadline = time.time() + 120
        while not llama_ready() and time.time() < deadline:
            time.sleep(5)
        with urllib.request.urlopen(LLAMA + "/v1/models", timeout=10) as response:
            strata_model = json.load(response)["data"][0]["id"]
        return True
    except (OSError, subprocess.TimeoutExpired, ValueError, KeyError, IndexError) as error:
        print(f"Strata did not start ({error!r}, exit {locals().get('code')}; see {LOGS / 'strata.log'})", flush=True)
        stop_strata()
        return False


def stop_strata():
    global strata_model
    try:
        strata("launch", "--stop")
    except (OSError, subprocess.TimeoutExpired) as error:
        print(f"Strata did not stop: {error!r}", flush=True)
    strata_model = None


def start_llama():
    """True when the local server answers. False means it cannot be used and the run falls back to Ollama."""
    global llama_process, SERVER
    if llama_ready() and (SERVER != "strata" or strata_model):
        return True
    if SERVER == "strata":
        if start_strata():
            return True
        print("going on with llama-server", flush=True)
        SERVER = "llama"
        if llama_ready():
            return True
    try:
        weights, program = model_file(), LLAMA_DIR / "llama-server.exe"
        if not weights.is_file() or not program.is_file():
            raise OSError(f"missing {weights if not weights.is_file() else program}")
        LOGS.mkdir(parents=True, exist_ok=True)
        # Ollama keeps the CUDA backend in a subfolder; without this llama-server runs on the CPU alone.
        env = {**os.environ, "GGML_BACKEND_PATH": str(LLAMA_DIR / "cuda_v12" / "ggml-cuda.dll"),
               "PATH": f"{LLAMA_DIR / 'cuda_v12'};{LLAMA_DIR};{os.environ.get('PATH', '')}"}
        with open(LOGS / "llama-server.log", "w", encoding="utf-8") as log:
            llama_process = subprocess.Popen([str(program), "-m", str(weights), "--host", "127.0.0.1", "--port", str(LLAMA_PORT),
                                              *LLAMA_ARGS], env=env, stdout=subprocess.DEVNULL, stderr=log,
                                             creationflags=subprocess.CREATE_NO_WINDOW)
        (LOGS / "llama.pid").write_text(str(llama_process.pid))
    except (OSError, StopIteration, ValueError, KeyError) as error:
        print(f"llama-server cannot start: {error}", flush=True)
        return False
    print("starting llama-server (the model takes a minute or two to load)", flush=True)
    deadline = time.time() + LLAMA_START_SECONDS
    while time.time() < deadline and llama_process.poll() is None:
        if llama_ready():
            return True
        time.sleep(5)
    print(f"llama-server did not start (see {LOGS / 'llama-server.log'})", flush=True)
    stop_llama()
    return False


def stop_llama():
    """Stops the server this script started, or a leftover one from an earlier run, and frees its memory."""
    global llama_process
    if SERVER == "strata" or strata_model:
        stop_strata()
    pid_file = LOGS / "llama.pid"
    pids = {llama_process.pid} if llama_process else set()
    if pid_file.exists():
        try:
            pids.add(int(pid_file.read_text()))
        except ValueError:
            pass
    for pid in pids:
        # Only a process that really is llama-server: the number may have been reused since.
        found = subprocess.run(["tasklist", "/FI", f"PID eq {pid}", "/FO", "CSV", "/NH"], capture_output=True, text=True,
                               errors="replace").stdout
        if "llama-server" in found:
            subprocess.run(["taskkill", "/PID", str(pid), "/F"], capture_output=True)
    llama_process = None
    pid_file.unlink(missing_ok=True)


def stop_own_llama():
    """At exit, only the run that started a server stops it: `status` must not kill the queue's one."""
    if llama_process or strata_model:
        stop_llama()


atexit.register(stop_own_llama)


def llama_messages(messages):
    """The session as OpenAI-style messages: tool calls carry ids and string arguments, results point at their call."""
    converted, pending = [], []
    for message in messages:
        if message["role"] == "assistant":
            calls = []
            for call in message.get("tool_calls") or []:
                call_id = call.get("id") or f"call_{len(pending)}_{len(converted)}"
                pending.append(call_id)
                arguments = call["function"]["arguments"]
                calls.append({"id": call_id, "type": "function", "function": {
                    "name": call["function"]["name"],
                    "arguments": arguments if isinstance(arguments, str) else json.dumps(arguments)}})
            entry = {"role": "assistant", "content": message.get("content") or ""}
            if calls:
                entry["tool_calls"] = calls
            converted.append(entry)
        elif message["role"] == "tool":
            converted.append({"role": "tool", "tool_call_id": pending.pop(0) if pending else "call_unknown",
                              "content": message["content"]})
        else:
            converted.append({"role": message["role"], "content": message["content"]})
    return converted


def llama_ask(messages, think, tools, limit, timeout):
    """One llama-server request, answered in the shape Ollama's /api/chat uses so the callers do not change."""
    body = {"messages": llama_messages(messages), "max_tokens": limit, "stream": False, "reasoning_effort": REASONING[think],
            **SAMPLING}
    if tools:
        body["tools"] = tools
    if strata_model:
        body["model"] = strata_model
    request = urllib.request.Request(LLAMA + "/v1/chat/completions", json.dumps(body).encode(),
                                     {"Content-Type": "application/json"})
    try:
        with urllib.request.urlopen(request, timeout=timeout) as response:
            answer = json.load(response)
    except urllib.error.HTTPError as error:
        refused = OSError(f"llama-server refused the request: {error.read().decode('utf-8', 'replace')[:400]}")
        refused.code = error.code  # ask() lets a bad request through and falls back only when the server is gone
        raise refused from error
    choice = answer["choices"][0]
    calls = []
    for call in choice["message"].get("tool_calls") or []:
        try:
            arguments = json.loads(call["function"]["arguments"] or "{}")
        except ValueError:
            arguments = {"malformed_arguments": call["function"]["arguments"]}
        calls.append({"id": call.get("id"), "function": {"name": call["function"]["name"], "arguments": arguments}})
    message = {"role": "assistant", "content": choice["message"].get("content") or ""}
    if choice["message"].get("reasoning_content"):
        message["thinking"] = choice["message"]["reasoning_content"]
    if calls:
        message["tool_calls"] = calls
    finish = choice.get("finish_reason")
    return {"message": message, "prompt_eval_count": answer["usage"]["prompt_tokens"],
            "eval_count": answer["usage"]["completion_tokens"],
            "done_reason": "stop" if finish in ("stop", "tool_calls") else finish}


def consult(task, question, review=False):
    """Asks Claude for advice. An empty string means there is none to be had; the run carries on without."""
    if len(task.consults) >= task.max_consults:
        return ""
    prompt = (f"A small local coding model is working on task {task.id} in this Unreal Engine 5.8 project and is stuck. "
              f"Its task is .claude/handoff/{task.id}/TASK.md; its files are under Art/Generated/{task.id}/ (they are "
              "built on top of Source/). Read only what you need, then advise it: the cause and the exact change, in "
              "under 300 words. It cannot change "
              f"{task.locked or 'the existing specs'}. If the problem can only be solved by changing that, or by a "
              "person, start your answer with BLOCKED.\n\n" + question)
    if review:
        prompt = (f"A small local coding model planned task {task.id} in this Unreal Engine 5.8 project. Review "
                  f"Art/Generated/{task.id}/PLAN.md against .claude/handoff/{task.id}/TASK.md and the code. " + question)
    task.log(f"asking Claude ({len(task.consults) + 1} of {task.max_consults})")
    try:
        done = subprocess.run(CLAUDE, input=prompt, capture_output=True, text=True, encoding="utf-8",
                              errors="replace", timeout=900, cwd=REPO)
    except (OSError, subprocess.TimeoutExpired) as error:
        task.log(f"Claude did not answer: {error!r}")
        return ""
    answer = done.stdout.strip()
    if done.returncode != 0 or not answer:
        task.log(f"Claude did not answer (exit {done.returncode}): {(answer or done.stderr.strip())[:200]}")
        return ""
    task.consults.append(answer)
    with open(task.logs / "consults.md", "a", encoding="utf-8") as out:
        out.write(f"## Question\n{question}\n\n## Answer\n{answer}\n\n")
    return answer


def unload():
    """Frees the model's memory: the compiler needs it."""
    if BACKEND == "llama":
        stop_llama()  # it starts again by itself at the next question
    else:
        post("/api/generate", {"model": MODEL, "keep_alive": 0}, 120)


def tool(name, description, properties, required):
    schema = {"type": "object", "properties": {k: {"type": t} for k, t in properties.items()}, "required": required}
    return {"type": "function", "function": {"name": name, "description": description, "parameters": schema}}


TOOLS = [
    tool("ask_claude", "Ask a stronger model for advice. Only when you have read the relevant code and are still stuck; "
         "you get very few. Say what you tried and what happened.", {"question": "string"}, ["question"]),
    tool("list_dir", "List a folder under Source/, Docs/ or Engine/.", {"path": "string"}, ["path"]),
    tool("search", "Regex search under Source/ or Docs/, or in Unreal's headers under Engine/Source/Runtime "
         "(for example Engine/Source/Runtime/Core/Public/Containers) or Engine/Plugins.",
         {"pattern": "string", "path": "string"}, ["pattern"]),
    tool("read_file", "Read a project file, an engine header, or a file you wrote. Up to 300 lines.",
         {"path": "string", "start": "integer", "count": "integer"}, ["path"]),
    tool("write_file", "Write a whole file into the sandbox: for new files.", {"path": "string", "content": "string"},
         ["path", "content"]),
    tool("replace_in_file", "Change part of a file, project file or your own: 'old' is replaced by 'new'. 'old' must be "
         "copied exactly, with its indentation, and occur once. Everything else stays as it is. The changed file lands "
         "in the sandbox.", {"path": "string", "old": "string", "new": "string"}, ["path", "old", "new"]),
]


def tools_for(task, writable):
    def readable(name):
        if name.replace("\\", "/").split("/")[0] == "Engine":
            path = (ENGINE.parent / name).resolve()
            if not any(inside(path, (ENGINE / root).resolve()) for root in ENGINE_READABLE):
                raise ValueError("in the engine only Engine/Source/Runtime and Engine/Plugins can be read")
            if path.is_file() and path.suffix not in HEADERS:
                raise ValueError("only engine headers can be read")
            return path
        path = (REPO / name).resolve()
        if not any(inside(path, REPO / root) for root in READABLE):
            raise ValueError("only Source/, Docs/ and Engine/ can be read")
        return path

    def shown(file):
        base = ENGINE.parent if inside(file, ENGINE.resolve()) else REPO
        return file.relative_to(base.resolve()).as_posix()

    def list_dir(path):
        return "\n".join(sorted(p.name + ("/" if p.is_dir() else "") for p in readable(path).iterdir()))

    def search(pattern, path="Source"):
        rule, hits, root = re.compile(pattern), [], readable(path)
        anywhere = re.compile(pattern, re.M)  # a quick test of the whole file before going line by line
        kinds = HEADERS if inside(root, ENGINE.resolve()) else CODE
        for file in sorted([root] if root.is_file() else root.rglob("*")):
            if file.suffix not in kinds:
                continue
            content = file.read_text(encoding="utf-8-sig", errors="replace")
            if not anywhere.search(content):
                continue
            for number, line in enumerate(content.splitlines(), 1):
                if rule.search(line):
                    hits.append(f"{shown(file)}:{number}: {line.strip()[:160]}")
                    if len(hits) >= 60:
                        return "\n".join(hits) + "\n(more matches cut)"
        return "\n".join(hits) or "no matches"

    def read_file(path, start=1, count=250):
        file = (task.sandbox / path).resolve()
        if not (inside(file, task.sandbox) and file.is_file()):
            file = readable(path)
        lines = file.read_text(encoding="utf-8-sig", errors="replace").splitlines()
        start, count = max(1, int(start)), min(int(count), 300)
        part = "\n".join(lines[start - 1:start - 1 + count])
        rest = len(lines) - (start - 1 + count)
        return part + (f"\n({rest} more lines; read from {start + count})" if rest > 0 else "")

    def target(path):
        """The sandbox file for a project path, if the model may write it now."""
        file = (task.sandbox / path).resolve()
        if not inside(file, task.sandbox) or file == task.sandbox:
            raise ValueError("write inside the sandbox only")
        if not writable(task.name(file)):
            raise ValueError(f"{path} may not be written in this phase")
        name = task.name(file)
        if name.endswith("Spec.cpp") and (REPO / name).is_file():
            raise ValueError(f"{path} is one of the project's tests: fix your code instead")
        return file

    def write_file(path, content):
        file = target(path)
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_text(content, encoding="utf-8")
        return f"wrote {path} ({len(content.splitlines())} lines)"

    def replace_in_file(path, old, new):
        file = target(path)
        source = file if file.is_file() else REPO / task.name(file)
        if not source.is_file():
            raise ValueError(f"{path} does not exist: create it with write_file")
        content = source.read_text(encoding="utf-8-sig")
        old, new = old.replace("\r\n", "\n"), new.replace("\r\n", "\n")
        found = content.count(old) if old else 0
        if found != 1:
            raise ValueError(f"'old' occurs {found} times in {path}: " + ("copy it exactly, with its tabs; read the "
                             "file first" if found == 0 else "include more surrounding lines"))
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_text(content.replace(old, new), encoding="utf-8")
        return f"changed {path}"

    def ask_claude(question):
        return consult(task, question) or "No advice available: decide yourself."

    return {"ask_claude": ask_claude, "list_dir": list_dir, "search": search, "read_file": read_file, "write_file": write_file,
            "replace_in_file": replace_in_file}


def trim(messages):
    """Drops old tool results and old file contents so a long session does not fill the context."""
    for message in messages[1:-8]:
        if message["role"] == "tool" and len(message["content"]) > 600:
            message["content"] = "(dropped to save room; read it again if you need it)"
        message.pop("thinking", None)
        for call in message.get("tool_calls") or []:
            arguments = call["function"]["arguments"]
            if len(arguments.get("content", "")) > 600:
                arguments["content"] = "(written; read the file if you need it)"


def use_ollama(why):
    global BACKEND
    print(f"{why}: going on with Ollama", flush=True)
    BACKEND = "ollama"
    stop_llama()
    start_ollama()


def ask(messages, think, tools, limit, timeout):
    if BACKEND == "llama":
        if start_llama():
            try:
                return llama_ask(messages, think, tools, limit, timeout)
            except OSError as error:
                # A bad request (code 4xx) or an answer that took too long is the caller's to see; only a server that
                # is gone or crashed sends the run to Ollama.
                if getattr(error, "code", 500) < 500 or isinstance(error, TimeoutError):
                    raise
                use_ollama(f"llama-server failed ({error})")
        else:
            use_ollama("llama-server is not available")
    body = {"model": MODEL, "messages": messages, "stream": False, "think": think, "keep_alive": "10m",
            "options": {"num_ctx": CONTEXT, "num_predict": limit}}
    if tools:
        body["tools"] = tools
    return post("/api/chat", body, timeout)


def compact(task, messages, written, label):
    """A fresh session that starts from the request and the model's own notes, or None if it wrote none."""
    wait_for_ci(task)
    order = ("Your context is nearly full and this session will be restarted. Write notes for yourself, without "
             "calling a tool: what is done, what is left, the exact class names and signatures from the code that "
             "you still need, mistakes to avoid, and the next step.")
    reply = ask(messages + [{"role": "user", "content": order}], "low", None, 6000,
                max(600, task.deadline - time.time()))
    notes = reply["message"].get("content", "").strip()
    if not notes:
        return None
    with open(task.logs / f"{label}-notes.md", "a", encoding="utf-8") as out:
        out.write(notes + "\n\n---\n\n")
    task.log(f"{label}: compacted into {len(notes)} characters of notes")
    files = "\n".join(f"- {name}" for name in sorted(written)) or "- none yet"
    return [{"role": "user", "content": f"{messages[0]['content'].split(RESTART)[0]}{RESTART}"
             f"Your notes:\n{notes}\n\nFiles you have written (read one before changing it):\n{files}\n\nCarry on."}]


RESTART = "\n\n# You are continuing an earlier session\n"


def agent(task, request, writable, think, label):
    """One model session with tools, until it answers without calling one."""
    run = tools_for(task, writable)
    messages = [{"role": "user", "content": request}]
    written, empty, compacted_at = set(), 0, -10
    for turn in range(1, MAX_TURNS + 1):
        wait_for_ci(task)
        if time.time() > task.deadline:
            task.log("time limit reached")
            return
        reply = ask(messages, think, TOOLS, 24000, max(600, task.deadline - time.time()))
        message = reply["message"]
        messages.append(message)
        used = reply.get("prompt_eval_count", 0) + reply.get("eval_count", 0)
        task.log(f"{label} {turn}: context {used}, out {reply.get('eval_count')}, {reply.get('done_reason')}")
        calls = message.get("tool_calls") or []
        if not calls:
            if reply.get("done_reason") == "stop" and message.get("content", "").strip():
                return
            empty += 1
            if empty > 2:
                task.log(f"{label}: no answer three times")
                return
            think = EFFORTS[max(0, EFFORTS.index(think) - 1)]
            task.log(f"{label}: empty reply, effort down to {think}")
            messages.append({"role": "user", "content": "Continue. Think less and act: call a tool now."})
            continue
        for call in calls:
            name, arguments = call["function"]["name"], call["function"]["arguments"]
            try:
                result = run[name](**arguments)
                if name in ("write_file", "replace_in_file"):
                    written.add(arguments["path"])
            except Exception as error:  # the model is told and can correct itself
                result = f"error: {error}"
            task.log(f"  {name} {arguments.get('path', '')} {arguments.get('pattern', '')}".rstrip())
            messages.append({"role": "tool", "tool_name": name, "content": result})
        (task.logs / f"{label}.json").write_text(json.dumps(messages, indent=1), encoding="utf-8")
        if used > CONTEXT * COMPACT_AT:
            # Compacting twice in a row means the notes did not help; dropping old results is what is left.
            fresh = compact(task, messages, written, label) if turn - compacted_at > 2 else None
            if fresh:
                messages, compacted_at = fresh, turn
            else:
                trim(messages)


# ---------------------------------------------------------------- build and test

def editor_running(headless=True):
    """With headless=False only an editor with a window counts, not UnrealEditor-Cmd."""
    out = subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout
    return ("UnrealEditor" if headless else "UnrealEditor.exe") in out


def refresh_mirror(task):
    """The copy of the project with the sandbox on top. Binaries and Intermediate stay, so builds are incremental."""
    # Content/ChillFarmGame: specs such as the region ones load the project's own data assets.
    for folder in ("Source", "Config", "Plugins", "Content/ChillFarmGame"):
        done = subprocess.run(["robocopy", str(REPO / folder), str(MIRROR / folder), "/MIR", "/XD", "Binaries",
                               "Intermediate", "/FP", "/NS", "/NC", "/NDL", "/NJH", "/NJS"], capture_output=True,
                              text=True, errors="replace")
        if done.returncode >= 8:
            raise SystemExit(f"copying {folder} failed")
        # A copied file keeps its old time, so UnrealHeaderTool takes the generated headers of the last task for
        # current and the build fails on a header that went back to an older version: stamp what was copied.
        for line in done.stdout.splitlines():
            text = re.sub(r"\d+(?:\.\d+)?%.*$", "", line.strip())  # robocopy appends its progress
            if text.lower().startswith(str(REPO / folder).lower()):  # robocopy prints the source path
                copied = MIRROR / folder / text[len(str(REPO / folder)):].lstrip("\\/")
                if copied.is_file():
                    os.utime(copied)
    scripts = MIRROR / ".claude" / "scripts"
    scripts.mkdir(parents=True, exist_ok=True)
    shutil.copy2(REPO / "ChillFarmGame.uproject", MIRROR)
    shutil.copy2(REPO / ".claude" / "scripts" / "ue-build.ps1", scripts)
    # UBT keeps a list of source files that misses the ones the last task added or took away: make it look again.
    for makefile in (MIRROR / "Intermediate" / "Build" / "Win64" / "x64").glob("ChillFarmGame*/*/Makefile.bin"):
        makefile.unlink()
    for file in task.sources():
        target = MIRROR / task.name(file)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(file, target)


def describe(line):
    """A compiler error with project paths and the line it points at."""
    text = line.replace(str(MIRROR) + "\\", "").replace(str(ENGINE), "Engine")
    found = re.match(r"\s*(.+?)\((\d+)(?:,\d+)?\)\s*:", line)
    if found and Path(found.group(1)).is_file():
        source = Path(found.group(1)).read_text(encoding="utf-8-sig", errors="replace").splitlines()
        number = int(found.group(2))
        if 0 < number <= len(source):
            text += f"\n    line {number}: {source[number - 1].strip()}"
    return text.replace("\\", "/")


def build(task, target):
    wait_for_ci(task)
    done = subprocess.run(["pwsh", "-NoProfile", "-File", str(MIRROR / ".claude" / "scripts" / "ue-build.ps1"),
                           "-Target", target], capture_output=True, text=True, errors="replace")
    if done.returncode == 0:
        return []
    log = re.search(r"^log: (.+)$", done.stdout, re.M)
    lines = Path(log.group(1).strip()).read_text(encoding="utf-8", errors="replace").splitlines() if log else []
    errors = list(dict.fromkeys(x.strip() for x in lines if re.search(r"\b(fatal )?error\b[^:]*:", x)))
    if not errors:
        errors = [x for x in done.stdout.splitlines() if x.strip()][-15:]
    task.log(f"{target}: {len(errors)} errors")
    return [describe(x) for x in errors[:20]]


def neighbours(task):
    """The task's spec filter, widened to the specs that include a header of an existing file the task changed."""
    changed = {Path(task.name(f)).stem + ".h" for f in task.sources() if (REPO / task.name(f)).is_file()}
    parts = task.spec.split("+")
    for spec in sorted((REPO / "Source").rglob("*Spec.cpp")):
        code = spec.read_text(encoding="utf-8-sig", errors="replace")
        if not changed & {Path(i).name for i in re.findall(r'^#include "([^"]+)"', code, re.M)}:
            continue
        for name in re.findall(r'DEFINE_SPEC\(\s*\w+\s*,\s*"(ChillFarmGame\.[\w.]+)"', code):
            if not any(name == p or name.startswith(p + ".") for p in parts):
                parts.append(name)
    return "+".join(parts)


def run_spec(task):
    wait_for_ci(task)
    wanted = neighbours(task)
    task.log(f"testing {wanted}")
    report = task.logs / "spec"
    shutil.rmtree(report, ignore_errors=True)
    try:
        subprocess.run([str(ENGINE / "Binaries" / "Win64" / "UnrealEditor-Cmd.exe"), str(MIRROR / "ChillFarmGame.uproject"),
                        f"-ExecCmds=Automation RunTests {wanted};Quit", "-TestExit=Automation Test Queue Empty",
                        "-unattended", "-nullrhi", "-nosplash", f"-ReportExportPath={report}",
                        f"-abslog={task.logs / 'spec.log'}"], capture_output=True, timeout=1200)
    except subprocess.TimeoutExpired:
        return ["the spec run did not finish in 20 minutes"]
    index = report / "index.json"
    if not index.is_file():
        return [f"the spec run produced no report; see {task.logs / 'spec.log'}"]
    tests = json.loads(index.read_text(encoding="utf-8-sig")).get("tests", [])
    if not tests:
        return [f"no test matched '{wanted}'"]
    failed = [f"no test matched '{part}'" for part in wanted.split("+")
              if not any(str(t.get("fullTestPath", "")).startswith(part) for t in tests)]
    unmatched = len(failed)
    for test in tests:
        if test.get("state") == "Success":
            continue
        messages = [e["event"]["message"] for e in test.get("entries", []) if e["event"]["type"] == "Error"]
        failed.append(f"test '{test.get('fullTestPath')}' failed: {'; '.join(messages)[:400]}")
    task.log(f"spec: {len(tests) - len(failed) + unmatched} of {len(tests)} passed")
    return failed[:20]


def check(task):
    """Returns (stage, errors); no errors means everything passed."""
    wait_for_ci(task)  # first: CI runs its own UnrealEditor-Cmd
    if not NO_SPECS and editor_running():
        raise SystemExit("close the Unreal editor first")
    unload()
    # Without specs, another session's headless run is no obstacle (UBT waits its turn), but an open editor's
    # Live Coding would fail the build, so that one is waited out.
    if NO_SPECS and editor_running(headless=False):
        task.log("paused: the Unreal editor is open")
        started = time.time()
        while editor_running(headless=False):
            time.sleep(60)
        task.deadline += time.time() - started
        task.log("resumed")
    refresh_mirror(task)
    errors = build(task, "ChillFarmGameEditor")
    if errors:
        return "editor build", errors
    if NO_SPECS:
        task.log("specs skipped (QWEN_NO_SPECS)")
    else:
        errors = run_spec(task)
        if errors:
            return "spec", errors
    errors = build(task, "ChillFarmGame")
    return ("game build", errors) if errors else ("all checks", [])


# ---------------------------------------------------------------- phases

def plan(task):
    allowed = {"PLAN.md"} | ({task.locked} if task.locked else set())
    request = task.intro() + "\n\n# This phase: plan only\n"
    request += ("Read the code you need, then write PLAN.md: the files you will add or change, class and function "
                "signatures, the existing APIs you will call, and a short list of open questions about the design "
                "with your suggestion for each. Do not write the implementation.")
    if task.locked:
        request += (f" Also write {task.locked}: one test per example under 'Examples that must hold', "
                    "using exactly the names in your plan.")
    agent(task, request, lambda name: name in allowed, task.effort, "plan")
    if (task.sandbox / "PLAN.md").is_file():
        review(task, allowed)
    print(f"\nRead {task.sandbox / 'PLAN.md'}, correct it, answer its questions in it, then run build.")


def review(task, allowed):
    """A second pair of eyes on the plan and the test that will be locked, before the developer reads them."""
    question = ("Nothing compiles the locked test before it is locked, so check it line by line for compile errors, "
                "and check its expected values against the examples. Check the plan for APIs that do not exist and for "
                "anything Unreal's header tool rejects. List only real problems, each with its fix, under 300 words. "
                "If there are none, answer exactly OK.")
    if task.locked:
        question = f"The locked test is Art/Generated/{task.id}/{task.locked}. " + question
    found = consult(task, question, review=True)
    if not found or found.strip().rstrip(".") == "OK":
        return
    request = (task.intro() + f"\n\n# A reviewer found problems\n{found}\n\nFix them in PLAN.md"
               + (f" and {task.locked}" if task.locked else "") + " with replace_in_file, then answer with one line.")
    agent(task, request, lambda name: name in allowed, task.effort, "review")
    with open(task.sandbox / "PLAN.md", "a", encoding="utf-8") as out:
        out.write(f"\n## Review by Claude (applied; check it was done)\n{found}\n")


def draft(task):
    request = task.intro() + "\n\n# This phase: write the code\nWrite every file of the task, then a short NOTES.md."
    existing = [task.name(p) for p in task.sources() if task.name(p) != task.locked]
    if existing:
        request += " An earlier attempt was cut off and left these; read and finish them: " + ", ".join(existing) + "."
    if task.locked:
        request += f" {task.locked} is the acceptance test: read it and make it pass. You cannot change it."
    agent(task, request, lambda name: name != task.locked and (name.startswith("Source/") or name == "NOTES.md"),
          task.effort, "draft")


def fix(task, stage, errors, number, effort, stuck, advice):
    request = task.intro() + "\n\n# Your current files\n"
    for file in task.sources():
        request += f"\n## {task.name(file)}\n```\n{file.read_text(encoding='utf-8', errors='replace')}\n```\n"
    request += f"\n# The {stage} failed\n" + "\n".join(errors)
    if stuck:
        request += ("\n\nThe last attempt left exactly these errors, so its idea was wrong. Read the declarations "
                    "involved before you write anything, and try a different approach.")
    if advice:
        request += f"\n\n# Advice from a stronger model: follow it\n{advice}"
    request += ("\n\nFix these. Read headers if unsure. Change files with replace_in_file, "
                "then answer with one line.")
    if task.locked:
        request += f" You cannot change {task.locked}."
    task.log(f"fix{number}: effort {effort}")
    agent(task, request, lambda name: name != task.locked and name.startswith("Source/"), effort, f"fix{number}")


def second_look(task):
    """A fresh session reads the passed work against the task: a build cannot see what was left out."""
    (task.sandbox / "REVIEW.md").unlink(missing_ok=True)
    request = task.intro() + "\n\n# The work to review (it builds and its tests pass)\n"
    for file in task.sources():
        request += f"\n## {task.name(file)}\n```\n{file.read_text(encoding='utf-8', errors='replace')}\n```\n"
    request += ("\nYou did not write this; look for what is wrong with it. Compare it with the task's goal and examples: "
                "what is missing, what breaks after saving and loading or a new world, what a player would notice. "
                "Write REVIEW.md: at most five findings, each with file and why, or the single word None.")
    try:
        agent(task, request, lambda name: name == "REVIEW.md", task.effort, "second_look")
    except (Exception, SystemExit) as error:  # the checks passed; a failed review must not undo that
        task.log(f"second look failed: {error!r}")


def correct(task):
    """The reviewer's changes, made before the checks run again."""
    (task.sandbox / "RESULT.md").unlink(missing_ok=True)
    snapshot(task)
    fix(task, "review", [task.notes], 0, task.effort, False, "")


def report(task, status, stage, errors, rounds, started):
    lines = [f"# RESULT: {task.id}", "", "## Status", status, "", "## Files Created/Modified"]
    diffs = []
    for file in task.sources():
        original = REPO / task.name(file)
        if not original.is_file():
            lines.append(f"- {task.name(file)} (new)")
            continue
        lines.append(f"- {task.name(file)} (CHANGES AN EXISTING FILE, diff below)")
        diffs += difflib.unified_diff(original.read_text(encoding="utf-8-sig").splitlines(),
                                      file.read_text(encoding="utf-8-sig").splitlines(),
                                      task.name(file), task.name(file), lineterm="")
    lines += ["", "## Verification Output", f"- last stage: {stage}", f"- fix rounds: {rounds}",
              f"- minutes: {(time.time() - started) / 60:.0f}", f"- spec: {neighbours(task)}", f"- logs: {task.logs}"]
    if errors:
        lines += ["", "## Still failing", "```", *errors, "```"]
    if task.consults:
        lines += ["", f"## Claude was consulted {len(task.consults)} time(s)"]
        for answer in task.consults:
            lines += ["", answer]
    review_file = task.sandbox / "REVIEW.md"
    if status == "SUCCESS" and review_file.is_file():
        lines += ["", "## Second look by Qwen (unverified)", review_file.read_text(encoding="utf-8").strip()]
    if diffs:
        lines += ["", "## Changes to existing files", "```diff", *diffs, "```"]
    lines += ["", "## Notes for Reviewer",
              ("- Specs were NOT run (QWEN_NO_SPECS): passing only means it builds." if NO_SPECS else
               "- Passing means it builds and the spec passes, not that the design is right."),
              "- Check the spec's expected values: unless it is the locked acceptance spec, the model wrote them."]
    (task.sandbox / "RESULT.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
    task.log(f"{status}: {task.sandbox / 'RESULT.md'}")


def build_task(task):
    started = time.time()
    if task.plan_first and not (task.sandbox / "PLAN.md").is_file():
        raise SystemExit(f"{task.id}: run 'plan' first, or set 'plan_first: no' in TASK.md")
    snapshot(task)
    (task.sandbox / "APPLIED").unlink(missing_ok=True)
    if not (task.sandbox / "NOTES.md").is_file():  # the draft's last step: without it the draft was cut off
        draft(task)
    previous, rounds = None, 0
    effort, ceiling = EFFORTS.index(task.fix_effort), EFFORTS.index(task.max_effort)
    while True:
        stage, errors = check(task)
        if not errors:
            second_look(task)
            report(task, "SUCCESS", stage, errors, rounds, started)
            return
        signature = sorted(re.sub(r"\d+", "", e) for e in errors)
        stuck = signature == previous
        out_of_time = rounds >= task.max_rounds or time.time() > task.deadline
        # The same errors again: ask for advice and think harder; give up only when neither is possible.
        advice = ""
        if stuck and not out_of_time:
            advice = consult(task, f"The {stage} fails the same way twice:\n" + "\n".join(errors))
        hopeless = stuck and effort >= ceiling and not advice
        if out_of_time or hopeless or advice.startswith("BLOCKED"):
            report(task, "BLOCKED", stage, errors, rounds, started)
            return
        if stuck:
            effort = min(effort + 1, ceiling)
        previous, rounds = signature, rounds + 1
        fix(task, stage, errors, rounds, EFFORTS[effort], stuck, advice)


def digest(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()


def snapshot(task):
    """What the project's sources looked like when the task first built, so apply cannot overwrite later work."""
    base = task.sandbox / "base.json"
    if not base.is_file():
        files = (f for f in (REPO / "Source").rglob("*") if f.is_file())
        base.write_text(json.dumps({f.relative_to(REPO).as_posix(): digest(f) for f in files}), encoding="utf-8")


def result_status(sandbox):
    result = sandbox / "RESULT.md"
    if not result.is_file():
        return ""
    found = re.search(r"^## Status\n(\w+)", result.read_text(encoding="utf-8"), re.M)
    return found.group(1) if found else "?"


def apply(task):
    if result_status(task.sandbox) != "SUCCESS":
        raise SystemExit(f"{task.id} has not passed")
    base_file = task.sandbox / "base.json"
    if not base_file.is_file():
        raise SystemExit(f"{task.id} has no base.json (an older task): copy its files by hand")
    base = json.loads(base_file.read_text(encoding="utf-8"))
    files = [(f, REPO / task.name(f)) for f in task.sources()]
    moved = [task.name(f) for f, target in files if (digest(target) if target.is_file() else None) != base.get(task.name(f))]
    if moved:
        raise SystemExit("changed in the project since the task started, merge by hand: " + ", ".join(moved))
    for file, target in files:
        old = target.read_bytes() if target.is_file() else b""
        body = file.read_text(encoding="utf-8-sig").rstrip("\n") + "\n"
        newline = "\n" if old and b"\r\n" not in old else "\r\n"
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(body, encoding="utf-8-sig" if old.startswith(b"\xef\xbb\xbf") else "utf-8", newline=newline)
        print(("changed " if old else "new     ") + task.name(file))
        base[task.name(file)] = digest(target)  # so a later correction round can be applied too
    base_file.write_text(json.dumps(base), encoding="utf-8")
    (task.sandbox / "APPLIED").write_text("", encoding="utf-8")
    print("Now build and run the specs on the real project.")


def running():
    """The process id of a run that is going, or 0."""
    lock = LOGS / "run.lock"
    if not lock.is_file():
        return 0
    pid = int(lock.read_text() or 0)
    out = subprocess.run(["tasklist", "/FI", f"PID eq {pid}"], capture_output=True, text=True, errors="replace").stdout
    return pid if "python" in out.lower() else 0


def release():
    lock = LOGS / "run.lock"
    if lock.is_file() and lock.read_text() == str(os.getpid()):
        lock.unlink()


def status():
    print(f"a run is going (process {running()})" if running() else "no run is going")
    for file in sorted((REPO / ".claude" / "handoff").glob("QWEN-*/TASK.md")):
        task_id = file.parent.name
        sandbox = REPO / "Art" / "Generated" / task_id
        state = result_status(sandbox)
        if (sandbox / "APPLIED").is_file():
            state = "applied"
        elif not state:
            state = ("approved, not built" if (file.parent / "APPROVED").is_file()
                     else "planned, waiting for approval" if (sandbox / "PLAN.md").is_file() else "new")
        title = file.read_text(encoding="utf-8-sig").splitlines()[0].lstrip("# ")
        print(f"{task_id:12} {state:30} {title[:70]}")


def keep_awake():
    """Windows may not sleep while this process runs."""
    ctypes.windll.kernel32.SetThreadExecutionState(0x80000000 | 0x00000001)


def run_task(task, phase, until=0.0):
    task.deadline = time.time() + 3600 * task.max_hours  # counted from this task's own start
    if until:
        task.deadline = min(task.deadline, until)
    started = time.time()
    try:
        if phase == "plan":
            plan(task)
        else:
            if task.notes:
                correct(task)
            build_task(task)
    except (Exception, SystemExit) as error:  # one broken task must not cost the rest of the night
        task.log(f"stopped by an error: {error!r}")
        if phase == "build":
            report(task, "BLOCKED", "script", [str(error)], 0, started)
    qwen_trello.report(REPO, task, phase, task.log)


def waiting(tried):
    """The next (task id, phase) of the queue: approved builds first, then plans. None when there is nothing."""
    handoffs = sorted(p.parent for p in (REPO / ".claude" / "handoff").glob("*/TASK.md") if p.parent.name.startswith("QWEN-"))
    for phase in ("build", "plan"):
        for folder in handoffs:
            sandbox = REPO / "Art" / "Generated" / folder.name
            if (folder.name, phase) in tried or (sandbox / "RESULT.md").is_file():
                continue
            if phase == "build" and (folder / "APPROVED").is_file():
                return folder.name, phase
            planned = (sandbox / "PLAN.md").is_file()
            if phase == "plan" and not planned and "plan_first: no" not in (folder / "TASK.md").read_text("utf-8-sig"):
                return folder.name, phase
    return None


def main():
    arguments = [a for a in sys.argv[1:] if a not in ("--shutdown", "--watch")]
    until = 0.0  # --until HH:MM: the next time the clock shows it; no task starts or starts a fix round after
    if "--until" in arguments:
        at = arguments.index("--until")
        clock = datetime.datetime.strptime(arguments[at + 1], "%H:%M").time()
        end = datetime.datetime.combine(datetime.date.today(), clock)
        if end <= datetime.datetime.now():
            end += datetime.timedelta(days=1)
        until = end.timestamp()
        del arguments[at:at + 2]
    queue = arguments == ["queue"]
    command = arguments[0] if arguments else ""
    if command == "status":
        return status()
    if command == "apply" and len(arguments) == 2:
        return apply(Task(arguments[1]))
    notes = ""
    if command == "fix" and len(arguments) == 3:
        arguments, notes = arguments[:2], arguments[2]
    elif not queue and (len(arguments) < 2 or command not in ("plan", "build")):
        raise SystemExit(__doc__)
    if running():
        raise SystemExit(f"another run is going (process {running()}); 'status' shows the tasks")
    LOGS.mkdir(parents=True, exist_ok=True)
    (LOGS / "run.lock").write_text(str(os.getpid()))
    atexit.register(release)
    global BACKEND
    if BACKEND == "llama":
        stop_llama()  # a leftover server may hold the memory with the wrong settings
        try:
            model_file().stat()
            (LLAMA_DIR / "llama-server.exe").stat()
        except (OSError, StopIteration, ValueError, KeyError) as error:
            print(f"llama-server cannot be used ({error}): using Ollama", flush=True)
            BACKEND = "ollama"
    if BACKEND != "llama":
        start_ollama()
        try:
            urllib.request.urlopen(OLLAMA + "/api/version", timeout=5)
        except OSError:
            raise SystemExit("Ollama is not running: start it first")
    tasks = [] if queue else [Task(i) for i in arguments[1:]]
    keep_awake()
    for task in tasks:
        if command == "fix":
            task.notes = notes
        run_task(task, "build" if command == "fix" else command)
    tried = set()
    while queue and not (until and time.time() >= until):
        qwen_trello.sync(REPO, lambda line: print(line, flush=True))
        found = waiting(tried)  # looked up again each time: tasks may be added while it runs
        if not found:
            if "--watch" not in sys.argv:
                break
            unload()
            time.sleep(600)
            continue
        tried.add(found)
        try:
            tasks.append(Task(found[0]))
        except (Exception, SystemExit) as error:
            print(f"{found[0]} skipped: {error}", flush=True)
            continue
        run_task(tasks[-1], found[1], until)
    unload()
    if "--shutdown" in sys.argv and tasks:
        wait_for_ci(tasks[-1])
        # A delayed shutdown force-closes programs, which would lose unsaved work in an open editor.
        if editor_running():
            tasks[-1].log("not shutting down: the Unreal editor is open")
            return
        tasks[-1].log("shutting down in 5 minutes; 'shutdown /a' cancels")
        subprocess.run(["shutdown", "/s", "/t", "300", "/c",
                        "Qwen tasks finished. Run 'shutdown /a' to cancel."])


if __name__ == "__main__":
    main()
