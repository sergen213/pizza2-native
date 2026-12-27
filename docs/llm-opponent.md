# Play against a language model

A language model can be the boss of one or more computer players. It decides where they open restaurants, what they charge, how they advertise and
whom they sabotage. It plays by the same rules and prices as the computer players of the game, and it never helps you. Sometimes it says something
to you; the remark is shown for some seconds.

It is off until you switch it on. When the model does not answer, or answers nonsense, the game plays the computer player itself and
asks again later. The game never waits.

There are two ways: a **model server**, on this or another computer, or a **program that you already use** with a subscription, such as Claude Code or Codex.

## With a server

You need a program that runs the model, on this or another computer of your network. Any server with an OpenAI-style interface
(`/v1/chat/completions`) will do. Models that can **call tools** play best; 8,000 tokens of context are enough, 32,000 and more are better. A first question has about 2,600 tokens, every later one adds about 500, an answer usually has 300 to 600.

These programs listen only to their own computer at first. The commands below open them to your network. They ask for no password, so do this only in a
network that you trust, and allow the port in the firewall.

**Ollama** (port 11434)

```sh
ollama pull MODEL
OLLAMA_HOST=0.0.0.0 OLLAMA_CONTEXT_LENGTH=32768 ollama serve
```

When Ollama runs as a service: `sudo systemctl edit ollama.service`, enter the lines below, then `sudo systemctl restart ollama`.

```ini
[Service]
Environment="OLLAMA_HOST=0.0.0.0:11434"
Environment="OLLAMA_CONTEXT_LENGTH=32768"
```

**llama.cpp** (port 8080; `--jinja` is needed for tool calls)

```sh
llama-server -m model.gguf --jinja -c 32768 --host 0.0.0.0 --port 8080
```

**LM Studio** (port 1234): switch on "Serve on Local Network" in the settings of the server, or run `lms server start --bind 0.0.0.0`.

**vLLM** (port 8000): `vllm serve MODEL --host 0.0.0.0 --enable-auto-tool-choice --tool-call-parser PARSER`, with the parser that the documentation
of vLLM names for the model. Without these two options the game asks for JSON instead.

**Context and memory.** Every game is one conversation with each computer player. It grows, and the server goes on from what it has read before, so
answers stay quick. The numbers above are for 32,000 tokens. More context needs more memory on the graphics card: when the model does not fit any more, it becomes many times slower.
Then take 16384, or 8192 on a small card. That is playable; the conversation only begins anew more often, with the notes of the model.

The game asks the server how much it can read, and uses at most 128,000 tokens. When the server does not say it, the game takes 8,000, because
some servers cut off the beginning without a word. The test of the connection shows the number. If your server can read more, set **Length of a conversation**.

**Several computer players on one server** have a conversation each, and can push each other out of its memory. Then every question is read anew. What helps:

- llama.cpp keeps conversations that were pushed out in the main memory (`--cache-ram`, 8192 MiB at first), so usually nothing is needed. `-np 5` gives each of five
  players a place of its own on the graphics card; the number after `-c` is then divided among them, so multiply it, too.
- Ollama: `OLLAMA_NUM_PARALLEL=5`. It needs the memory for the context five times.
- vLLM keeps what it has read by itself, as long as there is room.
- Or let the model play only one or two of the computer players.

## With your subscription: Claude Code, Codex

The game can start a program that is installed on this computer, once for every decision. It is your own program with your own login. The makers of these programs have nothing to do with
this game, and each has its own rules for the use of a subscription: read them.

1. Install Claude Code or Codex, open a terminal and log in: `claude auth login` or `codex login`. The game never asks for your login, does not look at it and does not store it.
2. In the launcher, open **Opponents** and choose **Claude Code** or **Codex** under **Who decides**.
3. Press **Test the connection**. This is one real question and counts against your plan.

**It uses up your plan.** Each decision counts like a small question of your own. To keep that low, the game chooses a small model (`haiku`, `gpt-6-luna`), little thinking, and 6 instead of 12
requests for a day of the game. You can change all three. When the limit of the plan is reached, the game says so once, plays the computer players itself, and tries again after an hour.

**Keys.** If `ANTHROPIC_API_KEY` or `CODEX_API_KEY` is set in the environment, the program may bill this key and not your plan. The test warns you.

**What is switched off.** The program gets no tools, no files, no web, none of your MCP servers, hooks, skills or instructions, and works in an empty folder of its own. What the game cannot switch off:

- settings that an administrator has made for Claude Code on this computer, and their hooks;
- Codex still tells its model about a few tools, but the part that would run them is switched off, and its sandbox allows only reading.

The game ends the program after the longest wait, and at once when you load, leave or begin a new game.

**Its list of conversations.** The conversations are in the list of the program under the folder `~/.local/state/pizza2-native/opponent`. At its next start the game removes those that no saved game needs.

### Another program

**Own command** starts any program: the question comes to its input, the answer is JSON on its output. It is started without a shell; quotes keep words together.

```json
{"moves": [{"move": "set_prices", "restaurant": 1001, "percent": 130}, {"move": "wait", "hours": 6}], "say": "My oven is hotter than yours!", "note": "open a second one next"}
```

`say` and `note` may be left out. The question explains all moves. This program gets every question in full, and what it may do on this computer is up to you.

## Switch it on

In the launcher, open **Opponents**, choose who decides. For a server, enter the address of the server, such as `192.168.1.5:11434`, and press **Test the connection**. The test lists the models,
lets one of them decide on a move in a small made-up company, and shows how long that took. The first answer takes longest, because the server
loads the model. Then switch on **Play against a language model**.

Without the launcher:

```sh
pizza2-native --test-llm 192.168.1.5:11434                     # only the test
pizza2-native --llm 192.168.1.5:11434 --llm-model NAME         # for this session
pizza2-native --llm --llm-players 1,3                          # address and the rest from the settings
pizza2-native --llm claude                                     # or codex; the same with --test-llm
pizza2-native --llm-command "ask-model --fast"                 # any other program
pizza2-native --no-llm                                         # not this time
```

## How fast it must be

A day of the game takes 15 minutes at normal speed, and each computer player may ask 12 times a day: every 75 seconds. The server works on one request at a time.
A model that needs 10 seconds for an answer has time enough for five computer players. An answer contains up to five moves.

At eight times the speed a day takes less than two minutes. The same model then manages about 8 answers a day for one computer player, but only 2 for each of five,
and its moves come some hours of the game late. They still work, because the game checks each move when it is made; the opponents are just less active. The number of
requests does not grow with the speed. For fast games choose a small model, or let it play only one or two of the computer players.

**Thinking**: many models think before they answer, and that takes most of the time. When yours does, choose `low`: the answers come in a few seconds
and make sense. Without a choice the server decides, which is often the slowest way.

At the start of a new game all computer players rest for some hours of the game, so the first moves come late.

## In the game

F10 shows in the game whether the model is thinking, its last move, how long it took, and the last error.

When you save, a small file is written beside the saved game, such as `save_000.piz.minds`: the notes of the model, its last moves, the prices it chose, and its conversation. When you load the game,
the model goes on from there and knows nothing of what came later. Without the file the game loads as well, and the model begins without memory. When the conversation is gone,
or somebody else decides now, a new one begins with the notes. The saved game itself stays readable for the original program.

## Settings

They are in the section `[llm]` of `~/.config/pizza2-native/config.ini`.

| Setting | Default | Meaning |
|---|---|---|
| `enabled` | `false` | |
| `partner` | `server` | who decides: `server`, `claude`, `codex` or `command` |
| `command` | | the program for `command` |
| `address` | | `host:port`, `http://host:port` or a whole address that ends with `/v1`. `https://` works too |
| `model` | | empty: the first one of the server |
| `claude_model`, `codex_model` | | the same for the programs; empty: a small one |
| `context` | `0` | most tokens of one conversation; `0`: what the server can read, at most 131072, and 16384 for a program |
| `thinking` | | sent as `reasoning_effort`: `none`, `low`, `medium`, `high`, or what the server offers. Empty: as the server likes |
| `key` | | only for servers that want one. `PC2_LLM_KEY` in the environment wins over it |
| `players` | `all` | or the numbers of computer players, 1 to 5: `1,3` |
| `timeout` | `120` | seconds to wait for an answer |
| `pause` | `5` | least seconds between two requests |
| `requests_a_day` | `-1` | of each computer player for one played day (15 minutes at normal speed), spread over the day; `0`: no limit, `-1`: 12 for a server and 6 for a program |
| `requests` | `0` | altogether, until you leave the game; `0`: no limit |
| `parallel` | `1` | requests at the same time. More only for servers that can do it; the others make every answer slower |
| `log` | `false` | write requests and answers to `~/.local/state/pizza2-native/logs/llm.log` |

## What is sent

Each request contains what the computer player knows: his own company, sites for sale, what everybody can look up about the other companies, among them the names of
your company and your player, the news about his company, and the results of his last moves. Nothing else about you or your computer is sent, and nothing
goes to anybody but the server that you entered. Claude Code sends the same to Anthropic, and Codex to OpenAI, under your account and their terms. `http://` is not encrypted; use `https://` outside of your own network.

The key is sent only to that server and never written to a log. While one is stored, only you can read the settings file.

## When it does not work

- **Nobody answers at this address**: the server listens only to its own computer (see above), the port is wrong, or a firewall is in the way. From this computer,
  `curl http://ADDRESS:PORT/v1/models` must show a list.
- **The certificate of the server was refused**: `https://` needs a certificate that this computer trusts. In your own network use `http://`, or add
  the authority of the certificate to the trusted ones of the system. The system needs the package `ca-certificates`.
- **No encrypted connection to the server**: the server has no `https://`. Ollama and llama.cpp have none by themselves; use `http://`.
- **The key is missing or wrong**: enter the key that belongs to this server.
- **The server reports an error of its own**: the line below says what is wrong there; often the model does not fit into the memory.
- **The program cannot be used**: it is not installed, or in an unusual place. The game looks in `PATH` and in the usual folders, such as `~/.local/bin`.
- **You have to log in**: do it in the program itself, in a terminal: `claude auth login` or `codex login`.
- **The answer took too long**: allow more time, or choose a smaller model or one that does not think first.
- **The answer cannot be used**: the model does not understand the task. Try another one, best one that can call tools. With `log` you see what it wrote.
- **The computer players are too passive**: more requests a day, or a faster model.
