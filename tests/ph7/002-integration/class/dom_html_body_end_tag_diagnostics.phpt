--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument reports the body's misplaced end tags as php's lexbor does
--DESCRIPTION--
In the body, an end tag whose element is not in its scope (button scope for
</p>, list item scope for </li>, any heading for </hN>) -- or, for any other
end tag, one that meets a special element before its own -- raises
unexpected-closed-token. One whose element is there but would not be the
current node once the implied end tags are generated raises
unexpected-element-in-open-elements-stack. </form> asks about the form the
pointer names. Both errors sit at the tag's name.
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) {
    if (str_contains($str, 'tree error')) {
        $errs[] = preg_replace('/^.*tree error (\S+) in Entity, line: \d+, column: ([\d-]+).*$/', '$1 $2', $str);
    }
    return true;
});
$cases = ["</p>", "<p><span></p>", "<p><div></p>", "<p><button></p>", "<p></p></p>", "</div>", "<div><span></div>",
          "<div></div></div>", "<div><p></div>", "<main><span></main>", "<button><p></button>", "</li>",
          "<li><span></li>", "<ul><li><div></li>", "<li></li></li>", "<li><p></li>", "</dt>", "<dd><span></dd>",
          "</h1>", "<h1><span></h1>", "<h1></h2>", "<h2></h1>", "</marquee>", "<object><span></object>",
          "<object></object></object>", "</form>", "<form></form>", "<form><div></form>", "<form></form></form>",
          "</x>", "<x></x>", "<span></span></span>", "<span><div></span>", "<x><y></x>", "</table>", "</td>",
          "</option>", "</svg>", "<svg></svg></svg>", "</head>", "</noframes>", "</br>", "</body>", "</html>"];
foreach ($cases as $c) {
    $errs = [];
    Dom\HTMLDocument::createFromString("<!doctype html><body>$c");
    echo str_pad(json_encode($c), 30), implode(' | ', $errs), "\n";
}

--EXPECT--
"<\/p>"                       unexpected-closed-token 24
"<p><span><\/p>"              unexpected-element-in-open-elements-stack 33
"<p><div><\/p>"               unexpected-closed-token 32
"<p><button><\/p>"            unexpected-closed-token 35
"<p><\/p><\/p>"               unexpected-closed-token 31
"<\/div>"                     unexpected-closed-token 24-26
"<div><span><\/div>"          unexpected-element-in-open-elements-stack 35-37
"<div><\/div><\/div>"         unexpected-closed-token 35-37
"<div><p><\/div>"             
"<main><span><\/main>"        unexpected-element-in-open-elements-stack 36-39
"<button><p><\/button>"       
"<\/li>"                      unexpected-closed-token 24-25
"<li><span><\/li>"            unexpected-element-in-open-elements-stack 34-35
"<ul><li><div><\/li>"         unexpected-element-in-open-elements-stack 37-38
"<li><\/li><\/li>"            unexpected-closed-token 33-34
"<li><p><\/li>"               
"<\/dt>"                      unexpected-closed-token 24-25
"<dd><span><\/dd>"            unexpected-element-in-open-elements-stack 34-35
"<\/h1>"                      unexpected-closed-token 24-25
"<h1><span><\/h1>"            unexpected-element-in-open-elements-stack 34-35
"<h1><\/h2>"                  unexpected-element-in-open-elements-stack 28-29
"<h2><\/h1>"                  unexpected-element-in-open-elements-stack 28-29
"<\/marquee>"                 unexpected-closed-token 24-30
"<object><span><\/object>"    unexpected-element-in-open-elements-stack 38-43
"<object><\/object><\/object>"unexpected-closed-token 41-46
"<\/form>"                    unexpected-closed-token 24-27
"<form><\/form>"              
"<form><div><\/form>"         unexpected-element-in-open-elements-stack 35-38
"<form><\/form><\/form>"      unexpected-closed-token 37-40
"<\/x>"                       unexpected-closed-token 24
"<x><\/x>"                    
"<span><\/span><\/span>"      unexpected-closed-token 37-40
"<span><div><\/span>"         unexpected-closed-token 35-38
"<x><y><\/x>"                 unexpected-element-in-open-elements-stack 30
"<\/table>"                   unexpected-closed-token 24-28
"<\/td>"                      unexpected-closed-token 24-25
"<\/option>"                  unexpected-closed-token 24-29
"<\/svg>"                     unexpected-closed-token 24-26
"<svg><\/svg><\/svg>"         unexpected-closed-token 35-37
"<\/head>"                    unexpected-closed-token 24-27
"<\/noframes>"                unexpected-closed-token 24-31
"<\/br>"                      
"<\/body>"                    
"<\/html>"                    
