# Play against a language model

A language model can be the boss of one or more computer players. It decides where they open restaurants, what they charge, how they advertise and
whom they sabotage. It plays by the same rules and prices as the computer players of the game, and it never helps you. Sometimes it says something
to you; the remark is shown for some seconds.

It is off until you switch it on. When the model does not answer, or answers nonsense, the game plays the computer player itself and
asks again later. The game never waits.

## Start a server

You need a program that runs the model, on this or another computer of your network. Any server with an OpenAI-style interface
(`/v1/chat/completions`) will do. Models that can **call tools** play best; 8,000 tokens of context are enough. A request has about 2,000 to 3,000 tokens, an answer usually 300 to 600.

These programs listen only to their own computer at first. The commands below open them to your network. They ask for no password, so do this only in a
network that you trust, and allow the port in the firewall.

**Ollama** (port 11434)

```sh
ollama pull MODEL
OLLAMA_HOST=0.0.0.0 OLLAMA_CONTEXT_LENGTH=8192 ollama serve
```

When Ollama runs as a service: `sudo systemctl edit ollama.service`, enter the lines below, then `sudo systemctl restart ollama`.

```ini
[Service]
Environment="OLLAMA_HOST=0.0.0.0:11434"
Environment="OLLAMA_CONTEXT_LENGTH=8192"
```

**llama.cpp** (port 8080; `--jinja` is needed for tool calls)

```sh
llama-server -m model.gguf --jinja -c 8192 --host 0.0.0.0 --port 8080
```

**LM Studio** (port 1234): switch on "Serve on Local Network" in the settings of the server, or run `lms server start --bind 0.0.0.0`.

**vLLM** (port 8000): `vllm serve MODEL --host 0.0.0.0 --enable-auto-tool-choice --tool-call-parser PARSER`, with the parser that the documentation
of vLLM names for the model. Without these two options the game asks for JSON instead.

## Switch it on

In the launcher, open **Opponents**, enter the address of the server, such as `192.168.1.5:11434`, and press **Test the connection**. The test lists the models,
lets one of them decide on a move in a small made-up company, and shows how long that took. The first answer takes longest, because the server
loads the model. Then switch on **Play against a language model**.

Without the launcher:

```sh
pizza2-native --test-llm 192.168.1.5:11434                     # only the test
pizza2-native --llm 192.168.1.5:11434 --llm-model NAME         # for this session
pizza2-native --llm --llm-players 1,3                          # address and the rest from the settings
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

When you save, a small file is written beside the saved game, such as `save_000.piz.minds`: the notes of the model, its last moves and the prices it chose. Without
it the game loads as well, and the model begins without memory. The saved game itself stays readable for the original program.

## Settings

They are in the section `[llm]` of `~/.config/pizza2-native/config.ini`.

| Setting | Default | Meaning |
|---|---|---|
| `enabled` | `false` | |
| `address` | | `host:port`, `http://host:port` or a whole address that ends with `/v1`. `https://` works too |
| `model` | | empty: the first one of the server |
| `thinking` | | sent as `reasoning_effort`: `none`, `low`, `medium`, `high`, or what the server offers. Empty: as the server likes |
| `key` | | only for servers that want one. `PC2_LLM_KEY` in the environment wins over it |
| `players` | `all` | or the numbers of computer players, 1 to 5: `1,3` |
| `timeout` | `120` | seconds to wait for an answer |
| `pause` | `5` | least seconds between two requests |
| `requests_a_day` | `12` | of each computer player for one played day (15 minutes at normal speed), spread over the day; `0`: no limit |
| `requests` | `0` | altogether, until you leave the game; `0`: no limit |
| `parallel` | `1` | requests at the same time. More only for servers that can do it; the others make every answer slower |
| `log` | `false` | write requests and answers to `~/.local/state/pizza2-native/logs/llm.log` |

## What is sent

Each request contains what the computer player knows: his own company, sites for sale, what everybody can look up about the other companies, among them the names of
your company and your player, the news about his company, and the results of his last moves. Nothing else about you or your computer is sent, and nothing
goes to anybody but the server that you entered. `http://` is not encrypted; use `https://` outside of your own network.

The key is sent only to that server and never written to a log. While one is stored, only you can read the settings file.

## When it does not work

- **Nobody answers at this address**: the server listens only to its own computer (see above), the port is wrong, or a firewall is in the way. From this computer,
  `curl http://ADDRESS:PORT/v1/models` must show a list.
- **The certificate of the server was refused**: `https://` needs a certificate that this computer trusts. In your own network use `http://`, or add
  the authority of the certificate to the trusted ones of the system. The system needs the package `ca-certificates`.
- **No encrypted connection to the server**: the server has no `https://`. Ollama and llama.cpp have none by themselves; use `http://`.
- **The key is missing or wrong**: enter the key that belongs to this server.
- **The server reports an error of its own**: the line below says what is wrong there; often the model does not fit into the memory.
- **The answer took too long**: allow more time, or choose a smaller model or one that does not think first.
- **The answer cannot be used**: the model does not understand the task. Try another one, best one that can call tools. With `log` you see what it wrote.
- **The computer players are too passive**: more requests a day, or a faster model.
