"""PreToolUse hook for the Bash and PowerShell tools.

Asks before git commit and push, and blocks git stash changes, Claude attribution in commit
messages and direct codex calls. It catches slips, not a deliberate workaround: a command hidden
in a string (bash -c, pwsh -Command, a script file) is not looked into.
"""

import json
import os
import re
import sys

ATTRIBUTION = re.compile(r"co-authored-by:\s*claude|noreply@anthropic\.com|generated with \[?claude code", re.I)
# Bodies of bash heredocs and PowerShell here-strings are text, not commands.
HEREDOC = re.compile(r"<<-?[ \t]*(['\"]?)(\w+)\1([^\n]*)\n.*?^[ \t]*\2[ \t]*$", re.S | re.M)
HERE_STRING = re.compile(r"@(['\"])[ \t]*\r?\n.*?^\1@", re.S | re.M)
TOKEN = re.compile(
    r"""(?P<comment>(?<!\S)\#[^\n]*)"""
    r"""|(?P<split>[;|&\n(){}]|`(?!\r?\n))"""
    r"""|(?P<space>[ \t\r]+|[\\`]\r?\n)"""
    r"""|(?P<word>(?:"(?:\\.|[^"\\])*"|'[^']*'|[^\s;|&(){}"'`]+)+)"""
)
# git options that come before the subcommand and take a separate value.
GIT_VALUE_OPTIONS = {"-C", "-c", "--git-dir", "--work-tree", "--namespace"}
PREFIXES = {"call", "command", "env", "nohup", "time", "then", "do", "else"}


def split_commands(text):
    text = HEREDOC.sub(r"\3\n", text)
    text = HERE_STRING.sub("HERESTRING", text)
    commands, words = [], []
    for match in TOKEN.finditer(text):
        if match.lastgroup == "word":
            words.append(match.group().replace('"', "").replace("'", ""))
        elif match.lastgroup == "split" and words:
            commands.append(words)
            words = []
    if words:
        commands.append(words)
    return commands


def program_and_args(words):
    while words and (words[0] in PREFIXES or re.match(r"[A-Za-z_]\w*=", words[0])):
        words = words[1:]
    if not words:
        return "", []
    name = re.split(r"[\\/]", words[0])[-1].lower()
    return re.sub(r"\.(exe|cmd|bat|ps1)$", "", name), words[1:]


def git_subcommand(args):
    index = 0
    while index < len(args) and args[index].startswith("-"):
        index += 2 if args[index] in GIT_VALUE_OPTIONS else 1
    if index >= len(args):
        return "", []
    return args[index], args[index + 1:]


def message_files(args, cwd):
    """The text of the files given to git commit with -F or --file."""
    for index, arg in enumerate(args):
        path = None
        if arg in ("-F", "--file") and index + 1 < len(args):
            path = args[index + 1]
        elif arg.startswith("--file="):
            path = arg.split("=", 1)[1]
        if path and path != "-":
            try:
                with open(os.path.join(cwd, path), encoding="utf-8", errors="replace") as file:
                    yield file.read()
            except OSError:
                pass


def check(command, cwd):
    """Returns (decision, reason), or None to leave the call to the usual permissions."""
    asks = []
    for words in split_commands(command):
        program, args = program_and_args(words)
        if program == "codex" and args[:1] not in (["--version"], ["--help"], ["login"]):
            return "deny", "Call Codex through /codex-task (.claude/scripts/run-codex.ps1), not directly (CLAUDE.md)."
        if program != "git":
            continue
        subcommand, rest = git_subcommand(args)
        if subcommand == "stash" and rest[:1] not in (["list"], ["show"], ["-h"]):
            return "deny", "Leave the git stash alone; only 'git stash list' and 'git stash show' are allowed."
        if subcommand == "commit":
            if any(ATTRIBUTION.search(text) for text in [command, *message_files(rest, cwd)]):
                return "deny", "Commit messages here carry no Claude trailers or attribution. Remove them and retry."
        if subcommand in ("commit", "push"):
            asks.append(f"git {subcommand}")
    if asks:
        return "ask", f"{' and '.join(asks)}: only when you asked for it."
    return None


def main():
    data = json.load(sys.stdin)
    result = check(data.get("tool_input", {}).get("command", ""), data.get("cwd") or ".")
    if result:
        decision, reason = result
        print(json.dumps({"hookSpecificOutput": {
            "hookEventName": "PreToolUse",
            "permissionDecision": decision,
            "permissionDecisionReason": reason,
        }}))


if __name__ == "__main__":
    main()
