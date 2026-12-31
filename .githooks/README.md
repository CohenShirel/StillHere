# .githooks

Two git hooks that run on the development machine. `tools/setup-dev.sh` turns them on with
`git config core.hooksPath .githooks`.

| Hook | When | What it does |
|---|---|---|
| `pre-commit` | before every commit that touches a `.c`, `.h` or make file | runs `make check`: format check, build with `-Werror`, unit tests |
| `commit-msg` | after the message is written | checks the first line: `<type>(<scope>): <summary>`, at most 72 characters ([Conventional Commits](https://www.conventionalcommits.org)) |

GitHub runs the checks of `pre-commit` again, and more, for every pull request to `main`
(`.github/workflows/ci.yml`). The commit message is checked only by the hook.
