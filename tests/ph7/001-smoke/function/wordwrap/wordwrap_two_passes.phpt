--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
wordwrap() follows php's two passes: in-place replacement for a one-byte break without cutting, inserted breaks otherwise, where a break ending the string is text
--FILE--
<?php
/* php has two passes. A one-byte break that does not cut copies the text and
 * REPLACES bytes: a space at the width becomes the break, so does the last space
 * once a word runs past it, and an existing break byte resets the line wherever
 * it stands. Otherwise breaks are inserted, and an existing break counts only
 * with text after it -- one that ends the string is text, and is cut like it. */
foreach ([["abc-", 1, '-', true], ["abc-", 1, '-', false], ["-&\0-<x;-", 1, '-', true], ["ab cd ef", 2, '|', false], ["ab cd ef", 2, '||', false],
          ["a b ", 1, '|', false], ["a b|", 1, '|', false], ["xx--yy--", 2, '--', true], ["aa  bb", 1, "\n", false], ["word longword", 4, "\n", false],
          ["word longword", 4, "\n", true], ["a\nbbbbb c", 3, "\n", false], ["abc", -1, '|', false], ["ab cd", 0, '|', false]] as [$wwS, $wwW, $wwB, $wwC]) {
    echo json_encode([$wwS, $wwW, $wwB, $wwC]), ' ', json_encode(wordwrap($wwS, $wwW, $wwB, $wwC)), "\n";
}
?>
--EXPECT--
["abc-",1,"-",true] "a-b-c--"
["abc-",1,"-",false] "abc-"
["-&\u0000-<x;-",1,"-",true] "-&-\u0000-<-x-;--"
["ab cd ef",2,"|",false] "ab|cd|ef"
["ab cd ef",2,"||",false] "ab||cd||ef"
["a b ",1,"|",false] "a|b|"
["a b|",1,"|",false] "a|b|"
["xx--yy--",2,"--",true] "xx--yy----"
["aa  bb",1,"\n",false] "aa\n bb"
["word longword",4,"\n",false] "word\nlongword"
["word longword",4,"\n",true] "word\nlong\nword"
["a\nbbbbb c",3,"\n",false] "a\nbbbbb\nc"
["abc",-1,"|",false] "abc"
["ab cd",0,"|",false] "ab|cd"
