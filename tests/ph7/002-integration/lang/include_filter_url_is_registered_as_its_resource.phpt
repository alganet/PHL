--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An included php://filter url is registered under the resource it read
--FILE--
<?php
/* php's opened_path for php://filter is the inner stream's, so the included
 * unit's __FILE__ is the resource, get_included_files() lists the resource,
 * and an include_once of the plain file afterwards is already done. */
$dir = sys_get_temp_dir() . '/incfilter_' . getmypid();
@mkdir($dir);
file_put_contents("$dir/unit.inc", '<?php echo "ran as ", basename(__FILE__), "\n";');
chdir($dir);
var_dump(include_once 'php://filter/read=string.toupper/resource=unit.inc');
var_dump(include_once "$dir/unit.inc", require_once './unit.inc');
var_dump(include 'php://filter/read=string.tolower/resource=unit.inc');
var_dump(array_map('basename', array_slice(get_included_files(), 1)));
unlink("$dir/unit.inc");
chdir(sys_get_temp_dir());
rmdir($dir);
--EXPECT--
RAN AS unit.inc\Nint(1)
bool(true)
bool(true)
ran as unit.inc
int(1)
array(1) {
  [0]=>
  string(8) "unit.inc"
}
