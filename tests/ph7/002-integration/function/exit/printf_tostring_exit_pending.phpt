--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
an exit() inside a __toString() the printf family calls lets the format finish and write first
--FILE--
<?php
class PfxExit { function __toString(): string { echo "bye\n"; exit(0); } }
class PfxOk { function __toString(): string { echo "[ok]"; return 'K'; } }
register_shutdown_function(function () { echo "shutdown\n"; });
printf("before %s %s after\n", new PfxExit, new PfxOk);
echo "never\n";
--EXPECT--
bye
before   after
shutdown
