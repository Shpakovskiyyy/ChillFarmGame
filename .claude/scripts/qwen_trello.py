"""Trello as the queue's inbox and outbox, used by qwen-task.py.

Lists on the board: "Qwen: to plan" (you add cards), "Qwen: approved" (you move a card after reading its plan),
"Qwen: review" (the script moves it there with the result). Needs the environment variables TRELLO_API_KEY and
TRELLO_TOKEN; without them the queue runs from the handoff folders alone.

A card's description holds the sections of .claude/qwen/TASK.template.md; "Examples that must hold" is required.
The key and token are sent only to api.trello.com and are never printed.
"""
import json
import os
import re
import urllib.parse
import urllib.request

API = "https://api.trello.com/1"
BOARD = "iPGM1b06"  # ChillFarmGame
TO_PLAN, APPROVED, REVIEW = "Qwen: to plan", "Qwen: approved", "Qwen: review"
MARK = "[Qwen]"  # the script's comments; they are posted with your token, so this tells them from yours
TEMPLATE = ("## Goal\n<what the game can do>\n\n## My design decisions\n- <what you already know you want>\n\n"
            "## Examples that must hold\n- <a concrete case with numbers>\n\n## Out of scope\n- <what not to do>")


def configured():
    return bool(os.environ.get("TRELLO_API_KEY") and os.environ.get("TRELLO_TOKEN"))


def call(method, path, **fields):
    fields.update(key=os.environ["TRELLO_API_KEY"], token=os.environ["TRELLO_TOKEN"])
    data = urllib.parse.urlencode(fields)
    url, body = f"{API}{path}", None
    if method == "GET":
        url += "?" + data
    else:
        body = data.encode()
    try:
        with urllib.request.urlopen(urllib.request.Request(url, body, method=method), timeout=60) as response:
            return json.load(response)
    except OSError as error:  # the message of a urllib error can hold the address, and with it the token
        raise OSError(f"Trello {method} {path.split('/')[1]} failed: {getattr(error, 'code', 'no connection')}") from None


def lists():
    return {entry["name"]: entry["id"] for entry in call("GET", f"/boards/{BOARD}/lists")}


def cards(list_id):
    return call("GET", f"/lists/{list_id}/cards", fields="name,desc,idShort")


def comments(card_id):
    """Oldest first."""
    actions = call("GET", f"/cards/{card_id}/actions", filter="commentCard")
    return [a["data"]["text"] for a in reversed(actions)]


def comment(card_id, text):
    call("POST", f"/cards/{card_id}/actions/comments", text=f"{MARK} {text}"[:16000])


def comment_once(card_id, text):
    if f"{MARK} {text}"[:16000] not in comments(card_id):
        comment(card_id, text)


def task_id(card):
    return f"QWEN-C{card['idShort']}"


def task_text(card):
    """TASK.md for a card, or None when the card has no examples to hold the model to."""
    body = card["desc"].replace("\r\n", "\n").strip()
    examples = re.search(r"^#*\s*Examples that must hold\s*:?\s*$(.*?)(?=^#|\Z)", body, re.M | re.S | re.I)
    if not examples or not re.search(r"^\s*[-*]\s+(?!<)\S", examples.group(1), re.M):
        return None
    name = f"C{card['idShort']}"
    # Lines such as "- effort: high" on the card come first, so they win over the defaults below.
    own = [line for line in body.splitlines()
           if re.match(r"- (effort|fix_effort|max_effort|max_rounds|max_hours|max_consults):\s*\S+\s*$", line)]
    defaults = [f"- spec: ChillFarmGame.Qwen.{name}+ChillFarmGame.Farming+ChillFarmGame.Weather",
                f"- acceptance_spec: Source/ChillFarmGame/Tests/Qwen{name}AcceptanceSpec.cpp",
                "- plan_first: yes"]
    config = defaults + [line for line in own]
    return (f"# TASK: {task_id(card)} {card['name']}\n\n## Config (parsed)\n" + "\n".join(config) +
            f"\n\nThe acceptance spec is named ChillFarmGame.Qwen.{name}. It is run together with the project's farming "
            f"and weather specs, which must keep passing.\n\n{body}\n")


def sync(repo, log):
    """Turns new cards into tasks and moved cards into approvals."""
    if not configured():
        return
    try:
        ids = lists()
        missing = [n for n in (TO_PLAN, APPROVED, REVIEW) if n not in ids]
        if missing:
            log(f"Trello: the board has no list {', '.join(missing)}")
            return
        for list_name in (TO_PLAN, APPROVED):
            for card in cards(ids[list_name]):
                handoff = repo / ".claude" / "handoff" / task_id(card)
                if not (handoff / "TASK.md").is_file():
                    text = task_text(card)
                    if text is None:
                        comment_once(card["id"], "I need examples before I can start. Write the description like "
                                                 f"this:\n\n{TEMPLATE}")
                        continue
                    handoff.mkdir(parents=True, exist_ok=True)
                    (handoff / "TASK.md").write_text(text, encoding="utf-8")
                    (handoff / "card.txt").write_text(card["id"], encoding="utf-8")
                    log(f"Trello: new task {task_id(card)}")
                plan = repo / "Art" / "Generated" / task_id(card) / "PLAN.md"
                # Moving a card to approved approves the plan that exists; without one it is planned first.
                if list_name == APPROVED and plan.is_file() and not (handoff / "APPROVED").is_file():
                    notes = [c for c in comments(card["id"]) if not c.startswith(MARK)]
                    if notes:
                        with open(plan, "a", encoding="utf-8") as out:
                            out.write("\n## Notes from the developer at approval (these override the plan)\n" +
                                      "\n".join(f"- {note}" for note in notes) + "\n")
                    (handoff / "APPROVED").write_text("", encoding="utf-8")
                    log(f"Trello: {task_id(card)} approved")
    except OSError as error:
        log(str(error))


def report(repo, task, phase, log):
    """Tells the card what came of a plan or a build."""
    card_file = repo / ".claude" / "handoff" / task.id / "card.txt"
    if not configured() or not card_file.is_file():
        return
    card_id = card_file.read_text(encoding="utf-8").strip()
    sandbox = repo / "Art" / "Generated" / task.id
    try:
        if phase == "plan":
            plan = sandbox / "PLAN.md"
            if plan.is_file():
                comment(card_id, f"Plan for {task.id}. Read it, comment any answers, then move the card to "
                                 f"'{APPROVED}'.\n\n{plan.read_text(encoding='utf-8')}")
            else:
                comment(card_id, f"I could not write a plan. Log: {task.logs / 'run.log'}")
            return
        result = sandbox / "RESULT.md"
        text = result.read_text(encoding="utf-8") if result.is_file() else f"No result. Log: {task.logs / 'run.log'}"
        comment(card_id, text.split("## Changes to existing files")[0].strip() +
                f"\n\nFiles: Art/Generated/{task.id}/")
        call("PUT", f"/cards/{card_id}", idList=lists()[REVIEW], pos="top")
    except (OSError, KeyError) as error:
        log(f"Trello: could not report {task.id}: {error}")
