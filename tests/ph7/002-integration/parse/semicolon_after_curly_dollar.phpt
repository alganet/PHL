--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A ; right after the $ of an interpolated {$ is named, not taken for the end of the file
--FILE--
<?php
foreach ([
    'echo "a {$;b}";',
    'echo "a {$$;b}";',
    "\$x = <<<EOT\n  hello {\$;name}\n  EOT;",
    'echo "a {$b;}";',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), " @", $e->getLine(), "\n";
    }
}
$b = 1;
echo "a {$b} c\n";
--EXPECT--
"echo \"a {$;b}\";": syntax error, unexpected token ";", expecting variable or "{" or "$" @1
"echo \"a {$$;b}\";": syntax error, unexpected token ";", expecting variable or "{" or "$" @1
"$x = <<<EOT\n  hello {$;name}\n  EOT;": syntax error, unexpected token ";", expecting variable or "{" or "$" @2
"echo \"a {$b;}\";": syntax error, unexpected token ";", expecting "->" or "?->" or "[" @1
a 1 c
