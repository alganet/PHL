--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A malformed \u{} escape or heredoc indentation is a parse error, on php's line
--DESCRIPTION--
php's scanner refuses "\u{110000}", "\u{}" and a heredoc body line indented less
than (or differently from) its closing marker, so each is a parse error -- a
catchable ParseError under eval() or include -- and the heredoc refusal names
the body line that breaks the indentation. This engine raised them as compile
fatals, the heredoc one on the line the heredoc opened.
--FILE--
<?php
/* php's SCANNER refuses a malformed \u{...} escape and a heredoc body that breaks
 * its closing marker's indentation, so each is a parse error -- a ParseError under
 * eval() or include -- and the heredoc one names the line that breaks it. */
$cases = [
    'codepoint too large' => 'echo "\u{110000}";',
    'empty codepoint'     => "echo \"a\n\\u{}\";",
    'short body line'     => "echo <<<EOT\n    a\n  b\n    EOT;",
    'mixed indentation'   => "echo <<<EOT\n  a\n \tb\n  EOT;",
    'fine'                => "echo <<<EOT\n  a\n    b\n  EOT;\necho \"\\u{41}\\n\";",
];
foreach ($cases as $name => $code) {
    try {
        eval($code);
        echo "\n";
    } catch (ParseError $e) {
        echo "$name: ParseError: ", $e->getMessage(), " (line ", $e->getLine(), ")\n";
    }
}
?>
--EXPECT--
codepoint too large: ParseError: Invalid UTF-8 codepoint escape sequence: Codepoint too large (line 1)
empty codepoint: ParseError: Invalid UTF-8 codepoint escape sequence (line 2)
short body line: ParseError: Invalid body indentation level (expecting an indentation level of at least 4) (line 3)
mixed indentation: ParseError: Invalid indentation - tabs and spaces cannot be mixed (line 3)
a
  bA

