--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
output_add_rewrite_var(): the URL rewriter rewrites at each flush with the configuration of that moment, and keeps an unfinished tag back
--FILE--
<?php
var_dump(ini_get('url_rewriter.tags'), ini_get('url_rewriter.hosts'), ob_get_level());
var_dump(output_add_rewrite_var('sid', 'a b&c'));
var_dump(ob_get_level(), ob_list_handlers());
$st = ob_get_status(); unset($st['buffer_size'], $st['buffer_used']); var_dump($st);
echo '<a href="page.php">x</a> <form action="f.php"><input name="n"></form> <form action="http://other/x"><i></i></form>', "\n";
echo '<FORM method=post><b></b></FORM> <form action="/rel?q=1">', "\n";
echo '<form a="http://evil/x"></form><form></form>', "\n";
echo "<form\taction='q'>-</form><form action=>after</form><form action=\"x>y\">t</form>\n";
ini_set('url_rewriter.tags', 'a=href,area=href,frame=src,form=');
echo '<a href="p.php">1</a><a href="p.php?q=2#f">2</a><a href="http://h/p">3</a><a href="#m">4</a><a href="mailto:z@y">5</a>', "\n";
echo '<a href=p.php>6</a><a href = "s.php">7</a><a  title="t" href="u.php" >8</a><a href=\'v.php\'>9</a><A HREF="w.php">10</A>', "\n";
echo '<a href="//h/x">11</a><a href="http://h">12</a><a href="?only">13</a><a href="">14</a><img src="i.png"><br/>', "\n";
ob_flush();
echo '<a href="c.php"';
ob_flush();
echo '>split</a>', "\n";
ini_set('url_rewriter.hosts', 'h,Other');
echo '<a href="http://h/p">h</a><a href="http://H/p">H</a><a href="http://other/p">o</a><form action="http://other/f"></form>', "\n";
output_add_rewrite_var('two', '"q"');
echo '<a href="z.php">two</a><form></form>', "\n";
var_dump(output_reset_rewrite_vars());
echo '<a href="after.php">after</a><form></form>', "\n";
echo 'end <form>';
--EXPECT--
string(5) "form="
string(0) ""
int(0)
bool(true)
int(1)
array(1) {
  [0]=>
  string(12) "URL-Rewriter"
}
array(5) {
  ["name"]=>
  string(12) "URL-Rewriter"
  ["type"]=>
  int(0)
  ["flags"]=>
  int(112)
  ["level"]=>
  int(0)
  ["chunk_size"]=>
  int(0)
}
<a href="page.php?sid=a%20b%26c">x</a> <form action="f.php"><input type="hidden" name="sid" value="a b&amp;c" /><input name="n"></form> <form action="http://other/x"><i></i></form>
<FORM method=post><b></b></FORM> <form action="/rel?q=1"><input type="hidden" name="sid" value="a b&amp;c" />
<form a="http://evil/x"></form><form></form>
<form	action='q'><input type="hidden" name="sid" value="a b&amp;c" />-</form><form action=>after</form><form action="x><input type="hidden" name="sid" value="a b&amp;c" />y">t</form>
<a href="p.php?sid=a%20b%26c">1</a><a href="p.php?q=2&sid=a%20b%26c#f">2</a><a href="http://h/p">3</a><a href="#m">4</a><a href="mailto:z@y">5</a>
<a href=p.php?sid=a%20b%26c>6</a><a href = "s.php?sid=a%20b%26c">7</a><a  title="t" href="u.php?sid=a%20b%26c" >8</a><a href='v.php?sid=a%20b%26c'>9</a><A HREF="w.php?sid=a%20b%26c">10</A>
<a href="//h/x">11</a><a href="http://h">12</a><a href="?only&sid=a%20b%26c">13</a><a href="?sid=a%20b%26c">14</a><img src="i.png"><br/>
<a href="c.php?sid=a%20b%26c">split</a>
<a href="http://h/p">h</a><a href="http://H/p">H</a><a href="http://other/p">o</a><form action="http://other/f"></form>
<a href="z.php">two</a><form></form>
bool(true)
<a href="after.php">after</a><form></form>
end <form>