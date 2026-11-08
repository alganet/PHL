--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
After __halt_compiler the tokenizer scans three more tokens whatever they are, then hands back the rest whole
--FILE--
<?php
$codes = [
 "<?php __halt_compiler", "<?php __halt_compiler(", "<?php __halt_compiler();", "<?php __halt_compiler();ABC",
 "<?php __halt_compiler\n(\n)\n;ABC", "<?php __halt_compiler\nabc\ndef\nghi ABC",
 "<?php __halt_compiler() ?>\ndata", "<?php __halt_compiler() ?>\r\ndata\nmore", "<?php __halt_compiler() ?>data<?php echo 1;",
 "<?php __halt_compiler ?> x <?php y", "<?php __halt_compiler /* c */ ( // l\n ) ;tail", "<?php __halt_compiler(); \n\$x = 'str';",
 "<?php __halt_compiler(1+2);rest", "<?php __halt_compiler \"a\$b\" x;", "<?php __halt_compiler ('s') ;", "<?php __HALT_COMPILER();Z",
 "a<?php __halt_compiler();", "<?php __halt_compiler();\0\1\2", "<?php echo 1; __halt_compiler();<?php echo 2;",
 "<?php __halt_compiler(); /** d */", "<?php __halt_compiler()?>", "<?php __halt_compiler() <?php ;",
];
foreach ($codes as $i => $c) {
    echo "#$i\n";
    foreach (token_get_all($c) as $t) echo is_array($t) ? token_name($t[0]) . '@' . $t[2] . ':' . json_encode($t[1]) : json_encode($t), ' ';
    echo "\n";
    foreach (PhpToken::tokenize($c) as $t) echo $t->getTokenName(), '@', $t->line, '/', $t->pos, ' ';
    echo "\n";
}
--EXPECT--
#0
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 
#1
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" "(" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 (@1/21 
#2
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" "(" ")" ";" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 (@1/21 )@1/22 ;@1/23 
#3
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" "(" ")" ";" T_INLINE_HTML@1:"ABC" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 (@1/21 )@1/22 ;@1/23 T_INLINE_HTML@1/24 
#4
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" T_WHITESPACE@1:"\n" "(" T_WHITESPACE@2:"\n" ")" T_WHITESPACE@3:"\n" ";" T_INLINE_HTML@4:"ABC" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 T_WHITESPACE@1/21 (@2/22 T_WHITESPACE@2/23 )@3/24 T_WHITESPACE@3/25 ;@4/26 T_INLINE_HTML@4/27 
#5
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" T_WHITESPACE@1:"\n" T_STRING@2:"abc" T_WHITESPACE@2:"\n" T_STRING@3:"def" T_WHITESPACE@3:"\n" T_STRING@4:"ghi" T_INLINE_HTML@4:" ABC" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 T_WHITESPACE@1/21 T_STRING@2/22 T_WHITESPACE@2/25 T_STRING@3/26 T_WHITESPACE@3/29 T_STRING@4/30 T_INLINE_HTML@4/33 
#6
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" "(" ")" T_WHITESPACE@1:" " T_CLOSE_TAG@1:"?>\n" T_INLINE_HTML@1:"data" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 (@1/21 )@1/22 T_WHITESPACE@1/23 T_CLOSE_TAG@1/24 T_INLINE_HTML@1/27 
#7
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" "(" ")" T_WHITESPACE@1:" " T_CLOSE_TAG@1:"?>\r\n" T_INLINE_HTML@1:"data\nmore" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 (@1/21 )@1/22 T_WHITESPACE@1/23 T_CLOSE_TAG@1/24 T_INLINE_HTML@1/28 
#8
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" "(" ")" T_WHITESPACE@1:" " T_CLOSE_TAG@1:"?>" T_INLINE_HTML@1:"data<?php echo 1;" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 (@1/21 )@1/22 T_WHITESPACE@1/23 T_CLOSE_TAG@1/24 T_INLINE_HTML@1/26 
#9
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" T_WHITESPACE@1:" " T_CLOSE_TAG@1:"?>" T_INLINE_HTML@1:" x " T_OPEN_TAG@1:"<?php " T_STRING@1:"y" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 T_WHITESPACE@1/21 T_CLOSE_TAG@1/22 T_INLINE_HTML@1/24 T_OPEN_TAG@1/27 T_STRING@1/33 
#10
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" T_WHITESPACE@1:" " T_COMMENT@1:"\/* c *\/" T_WHITESPACE@1:" " "(" T_WHITESPACE@1:" " T_COMMENT@1:"\/\/ l" T_WHITESPACE@1:"\n " ")" T_WHITESPACE@2:" " ";" T_INLINE_HTML@2:"tail" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 T_WHITESPACE@1/21 T_COMMENT@1/22 T_WHITESPACE@1/29 (@1/30 T_WHITESPACE@1/31 T_COMMENT@1/32 T_WHITESPACE@1/36 )@2/38 T_WHITESPACE@2/39 ;@2/40 T_INLINE_HTML@2/41 
#11
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" "(" ")" ";" T_INLINE_HTML@1:" \n$x = 'str';" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 (@1/21 )@1/22 ;@1/23 T_INLINE_HTML@1/24 
#12
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" "(" T_LNUMBER@1:"1" "+" T_INLINE_HTML@1:"2);rest" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 (@1/21 T_LNUMBER@1/22 +@1/23 T_INLINE_HTML@1/24 
#13
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" T_WHITESPACE@1:" " "\"" T_ENCAPSED_AND_WHITESPACE@1:"a" T_VARIABLE@1:"$b" T_INLINE_HTML@1:"\" x;" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 T_WHITESPACE@1/21 "@1/22 T_ENCAPSED_AND_WHITESPACE@1/23 T_VARIABLE@1/24 T_INLINE_HTML@1/26 
#14
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" T_WHITESPACE@1:" " "(" T_CONSTANT_ENCAPSED_STRING@1:"'s'" ")" T_INLINE_HTML@1:" ;" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 T_WHITESPACE@1/21 (@1/22 T_CONSTANT_ENCAPSED_STRING@1/23 )@1/26 T_INLINE_HTML@1/27 
#15
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__HALT_COMPILER" "(" ")" ";" T_INLINE_HTML@1:"Z" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 (@1/21 )@1/22 ;@1/23 T_INLINE_HTML@1/24 
#16
T_INLINE_HTML@1:"a" T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" "(" ")" ";" 
T_INLINE_HTML@1/0 T_OPEN_TAG@1/1 T_HALT_COMPILER@1/7 (@1/22 )@1/23 ;@1/24 
#17
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" "(" ")" ";" T_INLINE_HTML@1:"\u0000\u0001\u0002" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 (@1/21 )@1/22 ;@1/23 T_INLINE_HTML@1/24 
#18
T_OPEN_TAG@1:"<?php " T_ECHO@1:"echo" T_WHITESPACE@1:" " T_LNUMBER@1:"1" ";" T_WHITESPACE@1:" " T_HALT_COMPILER@1:"__halt_compiler" "(" ")" ";" T_INLINE_HTML@1:"<?php echo 2;" 
T_OPEN_TAG@1/0 T_ECHO@1/6 T_WHITESPACE@1/10 T_LNUMBER@1/11 ;@1/12 T_WHITESPACE@1/13 T_HALT_COMPILER@1/14 (@1/29 )@1/30 ;@1/31 T_INLINE_HTML@1/32 
#19
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" "(" ")" ";" T_INLINE_HTML@1:" \/** d *\/" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 (@1/21 )@1/22 ;@1/23 T_INLINE_HTML@1/24 
#20
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" "(" ")" T_CLOSE_TAG@1:"?>" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 (@1/21 )@1/22 T_CLOSE_TAG@1/23 
#21
T_OPEN_TAG@1:"<?php " T_HALT_COMPILER@1:"__halt_compiler" "(" ")" T_WHITESPACE@1:" " "<" T_INLINE_HTML@1:"?php ;" 
T_OPEN_TAG@1/0 T_HALT_COMPILER@1/6 (@1/21 )@1/22 T_WHITESPACE@1/23 <@1/24 T_INLINE_HTML@1/25 
