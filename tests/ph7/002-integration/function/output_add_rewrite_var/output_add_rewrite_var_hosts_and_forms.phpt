--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
output_add_rewrite_var(): the URL rewriter's host list, separators, escaping and form rules
--FILE--
<?php
ini_set('url_rewriter.tags', 'a=href,area=href,form=,frame=src,a=title');
output_add_rewrite_var('sid', 'x');
echo '<a href="p.php" title="t.php">1</a><area href="r.php"><frame src="f.php">', "\n"; ob_flush();
ini_set('url_rewriter.hosts', 'h,Other');
echo '<a href="http://h/p">h</a><a href="http://H/p">H</a><a href="http://other/p">o</a><form action="http://other/f"></form><form action="http://Other/f"></form>', "\n"; ob_flush();
echo '<a href="https://h:8080/p?q#f">s</a><a href="ftp://h/p">ftp</a><a href="http://u:pw@h/p">up</a><a href="http://h:0/p">p0</a>', "\n"; ob_flush();
output_add_rewrite_var('two', '"q\'<>');
echo '<a href="z.php">two</a><form></form>', "\n"; ob_flush();
ini_set('arg_separator.output', '&amp;');
echo '<a href="z.php?a=1">sep</a>', "\n"; ob_flush();
ini_set('url_rewriter.hosts', '');
$_SERVER['HTTP_HOST'] = 'myhost:8080';
echo '<form action="http://myhost/x"></form><form action="http://MyHost/y"></form><form action="http://h/z"></form>', "\n"; ob_flush();
echo '<a href="http://myhost/x">l</a>', "\n"; ob_flush();
ob_end_clean();
var_dump(ob_get_level());
output_add_rewrite_var('three', '3');
var_dump(ob_get_level());
echo '<a href="none.php">no handler</a>', "\n";
--EXPECT--
<a href="p.php?sid=x" title="t.php">1</a><area href="r.php?sid=x"><frame src="f.php?sid=x">
<a href="http://h/p?sid=x">h</a><a href="http://H/p?sid=x">H</a><a href="http://other/p?sid=x">o</a><form action="http://other/f"><input type="hidden" name="sid" value="x" /></form><form action="http://Other/f"></form>
<a href="https://h:8080/p?q&sid=x#f">s</a><a href="ftp://h/p">ftp</a><a href="http://upw:@h/p?sid=x">up</a><a href="http://h/p?sid=x">p0</a>
<a href="z.php?sid=x&two=%22q%27%3C%3E">two</a><form><input type="hidden" name="sid" value="x" /><input type="hidden" name="two" value="&quot;q&#039;&lt;&gt;" /></form>
<a href="z.php?a=1&amp;sid=x&two=%22q%27%3C%3E">sep</a>
<form action="http://myhost/x"><input type="hidden" name="sid" value="x" /><input type="hidden" name="two" value="&quot;q&#039;&lt;&gt;" /></form><form action="http://MyHost/y"><input type="hidden" name="sid" value="x" /><input type="hidden" name="two" value="&quot;q&#039;&lt;&gt;" /></form><form action="http://h/z"></form>
<a href="http://myhost/x">l</a>
int(0)
int(0)
<a href="none.php">no handler</a>
