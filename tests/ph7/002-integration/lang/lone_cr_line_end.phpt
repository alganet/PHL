--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A lone carriage return ends a line: comments, line numbers and the closing tag
--FILE--
<?php
// Every line below ends in a lone carriage return.
$src = implode("\r", [
    '<?php',
    'echo __LINE__, " ";',
    '// a line comment ends here',
    'echo __LINE__, " ";',
    '# so does this one',
    'echo __LINE__, " ";',
    '/* a block',
    '   comment */ echo __LINE__, " ";',
    '$s = "two',
    'lines"; echo __LINE__, " ";',
    'function thrower() {',
    '    throw new Exception("x");',
    '}',
    'try { thrower(); } catch (Exception $e) { echo $e->getLine(), " "; }',
    '?>',
    'html<?php echo __LINE__, "\n";',
]);
$file = tempnam(sys_get_temp_dir(), 'lcr');
file_put_contents($file, $src);
include $file;
unlink($file);
try {
    eval("\r\r\$q = ;");
} catch (ParseError $e) {
    echo $e->getMessage(), " @", $e->getLine(), "\n";
}
echo eval("// comment\rreturn 'after the comment';"), "\n";
--EXPECT--
2 4 6 8 10 12 html16
syntax error, unexpected token ";" @3
after the comment
