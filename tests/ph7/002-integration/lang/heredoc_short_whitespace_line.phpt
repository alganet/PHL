--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A heredoc line of whitespace shorter than the closing indentation is an empty line
--FILE--
<?php
$s = <<<EOT
    a
  

    b
    EOT;
var_dump($s);
$t = <<<EOT
    a
 
    EOT;
var_dump($t);
$u = <<<EOT
    a
      
    EOT;
var_dump($u);
$w = <<<'EOT'
		a
	
		EOT;
var_dump($w);
--EXPECT--
string(5) "a


b"
string(2) "a
"
string(4) "a
  "
string(2) "a
"
