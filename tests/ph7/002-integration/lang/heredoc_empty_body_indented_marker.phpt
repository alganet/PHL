--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An empty heredoc or nowdoc closed by an indented marker is the empty string
--FILE--
<?php
$a = <<<END
  END;
var_dump($a);
$b = <<<'END'
    END;
var_dump($b);
$c = <<<END
		END;
var_dump($c);
$d = <<<END

  END;
var_dump($d);
var_dump(count(token_get_all("<?php <<<X\n  X;", TOKEN_PARSE)));
try { eval("return <<<X\n \tX;"); } catch (ParseError $e) { echo $e->getMessage(), "\n"; }
--EXPECT--
string(0) ""
string(0) ""
string(0) ""
string(0) ""
int(4)
Invalid indentation - tabs and spaces cannot be mixed
