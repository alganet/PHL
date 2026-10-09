--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A break/continue level is parsed as an expression, then screened as a value
--DESCRIPTION--
php's grammar is `break optional_expr ";"`: the operand is an ordinary
expression, so its parse errors are the expression's (`break $x + ;`, `break
isset;`, `break abstract;` naming the word with `expecting ";"`), a `break $x`
that ends the file wants its semicolon, and a `}` where the semicolon was due is
named as such. Only an operand that PARSED reaches the screen, which refuses
anything that is not a literal node -- `new A`, `print 1`, and a string that
interpolates (`"a$b"`, a heredoc with a variable) among them -- and every
refusal of the statement is reported on its operand's line: a heredoc's is the
line its body starts on, and with no operand it is the semicolon's.

PHL screened the operand by its TOKENS and never parsed it, so each of the parse
errors above was the non-integer fatal instead, `break new A;` and `break print
1;` were parse errors php does not raise, an interpolating string was a
"positive integers" literal, and the keyword's own line was reported.

`continue` landing on a switch warns whatever level reached it, and suggests one
level more only where some loop or switch encloses that switch; PHL suggested
`continue 2` with nothing outside to go to, and an explicit `continue 2` onto a
switch said nothing.

Each row is LINTED in a subprocess: php's compile fatals here are uncatchable
even inside eval(), so the diagnostic has to be read off a process of its own.
--SKIPIF--
<?php
if (!function_exists('proc_open') || stripos(PHP_OS, 'WIN') === 0) {
    echo "skip needs proc_open to lint each row in a process of its own (PHL has none on Windows)";
}
?>
--FILE--
<?php
$jumpExe = getenv('PHPT_TARGET_EXECUTABLE');
if ($jumpExe === false || $jumpExe === '') {
    $jumpExe = PHP_BINARY;
}
$jumpFile = sys_get_temp_dir() . DIRECTORY_SEPARATOR . 'phljumpexpr' . getmypid() . '.php';

/** Lint one snippet in a subprocess and answer its first diagnostic and line. */
function jumpLint($jumpSrc)
{
    global $jumpExe, $jumpFile;
    file_put_contents($jumpFile, "<?php\n" . $jumpSrc);
    $jumpSpec = array(0 => array('pipe', 'r'), 1 => array('pipe', 'w'), 2 => array('pipe', 'w'));
    $jumpProc = proc_open(array($jumpExe, '-l', $jumpFile), $jumpSpec, $jumpPipes);
    if (!is_resource($jumpProc)) {
        return 'could not lint';
    }
    fclose($jumpPipes[0]);
    $jumpOut = stream_get_contents($jumpPipes[1]) . stream_get_contents($jumpPipes[2]);
    fclose($jumpPipes[1]);
    fclose($jumpPipes[2]);
    proc_close($jumpProc);
    /* The two engines split lint output between the pipes differently; take the
     * first DIAGNOSTIC line wherever it landed. */
    foreach (preg_split('/\r?\n/', $jumpOut) as $jumpLine) {
        if (preg_match('/(Parse error|Fatal error|Warning):/', $jumpLine)) {
            $jumpLine = preg_replace('/ in \\S+ on line (\\d+)$/', ' @$1', $jumpLine);
            return preg_replace('/^PHP /', '', $jumpLine);
        }
    }
    return strpos($jumpOut, 'No syntax errors') !== false ? 'accepted' : 'no diagnostic';
}

$jumpRows = [
    'reserved word'          => 'while (1) { break abstract; }',
    'continue, reserved word' => 'while (1) { continue abstract; }',
    'dangling operator'      => 'while (1) { break $x + ; }',
    'open subscript'         => 'while (1) { break f(; }',
    'isset with no ('        => 'while (1) { break isset; }',
    'trailing after sum'     => 'while (1) { break 1 + 2 3; }',
    'trailing after parens'  => 'while (1) { break ($x) 1; }',
    'closing brace'          => 'while (1) { break $x }',
    'bare, closing brace'    => 'while (1) { continue }',
    'unmatched paren'        => 'break )',
    'end of file'            => 'while (1) { } break $x',
    'continue, end of file'  => 'while (1) { } continue $x',
    'new'                    => 'while (1) { break new A; }',
    'print'                  => 'while (1) { break print 1; }',
    'interpolation'          => 'while (1) { break "a$b"; }',
    'braced interpolation'   => 'while (1) { break "a{$b}"; }',
    'plain string'           => 'while (1) { break "a$"; }',
    'heredoc, interpolating' => "while (1) { break <<<X\na \$b\nX; }",
    'heredoc, plain'         => "while (1) { break <<<X\na\nX; }",
    'nowdoc'                 => "while (1) { break <<<'X'\na \$b\nX; }",
    'operand on next line'   => "while (1) { break\n\$x; }",
    'zero on next line'      => "while (1) { break\n0; }",
    'level on next line'     => "while (1) { break\n2\n; }",
    'paren on next line'     => "while (1) { break (\n2); }",
    'semicolon on next line' => "break\n;",
    'continue, next line'    => "while (1) { continue\n3; }",
    'switch, no outer'       => 'switch (1) { case 1: continue; }',
    'switch, in a loop'      => 'while (1) { switch (1) { case 1: continue; } }',
    'switch, 2 no outer'     => 'switch (1) { case 1: switch (2) { case 2: continue 2; } }',
    'switch, 2 in a loop'    => 'while (1) { switch (1) { case 1: switch (2) { case 2: continue 2; } } }',
    'switch, 3 over a loop'  => 'switch (1) { case 1: while (1) { switch (2) { case 2: continue 3; } } }',
    'switch, warning line'   => "switch (1) { case 1: continue\n; }",
    'loop past a switch'     => 'while (1) { switch (1) { case 1: continue 2; } }',
];
foreach ($jumpRows as $jumpLabel => $jumpSrc) {
    printf("%-24s %s\n", $jumpLabel, jumpLint($jumpSrc));
}
@unlink($jumpFile);
?>
--EXPECT--
reserved word            Parse error:  syntax error, unexpected token "abstract", expecting ";" @2
continue, reserved word  Parse error:  syntax error, unexpected token "abstract", expecting ";" @2
dangling operator        Parse error:  syntax error, unexpected token ";" @2
open subscript           Parse error:  syntax error, unexpected token ";" @2
isset with no (          Parse error:  syntax error, unexpected token ";", expecting "(" @2
trailing after sum       Parse error:  syntax error, unexpected integer "3", expecting ";" @2
trailing after parens    Parse error:  syntax error, unexpected integer "1", expecting ";" @2
closing brace            Parse error:  syntax error, unexpected token "}", expecting ";" @2
bare, closing brace      Parse error:  syntax error, unexpected token "}", expecting ";" @2
unmatched paren          Parse error:  Unmatched ')' @2
end of file              Parse error:  syntax error, unexpected end of file, expecting ";" @2
continue, end of file    Parse error:  syntax error, unexpected end of file, expecting ";" @2
new                      Fatal error:  'break' operator with non-integer operand is no longer supported @2
print                    Fatal error:  'break' operator with non-integer operand is no longer supported @2
interpolation            Fatal error:  'break' operator with non-integer operand is no longer supported @2
braced interpolation     Fatal error:  'break' operator with non-integer operand is no longer supported @2
plain string             Fatal error:  'break' operator accepts only positive integers @2
heredoc, interpolating   Fatal error:  'break' operator with non-integer operand is no longer supported @3
heredoc, plain           Fatal error:  'break' operator accepts only positive integers @3
nowdoc                   Fatal error:  'break' operator accepts only positive integers @3
operand on next line     Fatal error:  'break' operator with non-integer operand is no longer supported @3
zero on next line        Fatal error:  'break' operator accepts only positive integers @3
level on next line       Fatal error:  Cannot 'break' 2 levels @3
paren on next line       Fatal error:  Cannot 'break' 2 levels @3
semicolon on next line   Fatal error:  'break' not in the 'loop' or 'switch' context @3
continue, next line      Fatal error:  Cannot 'continue' 3 levels @3
switch, no outer         Warning:  "continue" targeting switch is equivalent to "break" @2
switch, in a loop        Warning:  "continue" targeting switch is equivalent to "break". Did you mean to use "continue 2"? @2
switch, 2 no outer       Warning:  "continue 2" targeting switch is equivalent to "break 2" @2
switch, 2 in a loop      Warning:  "continue 2" targeting switch is equivalent to "break 2". Did you mean to use "continue 3"? @2
switch, 3 over a loop    Warning:  "continue 3" targeting switch is equivalent to "break 3" @2
switch, warning line     Warning:  "continue" targeting switch is equivalent to "break" @3
loop past a switch       accepted
