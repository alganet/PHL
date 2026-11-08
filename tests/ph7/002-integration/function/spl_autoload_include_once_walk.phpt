--TEST--
spl_autoload() skips included files, walks on until the class exists, and drops a leading backslash
--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phl_sao_' . getmypid();
@mkdir($dir);
file_put_contents("$dir/saoprobe.inc", "<?php echo \"ran .inc\\n\";");
file_put_contents("$dir/saoprobe", "<?php echo \"ran bare\\n\";");
file_put_contents("$dir/saoprobe.php.inc", "<?php echo \"ran .php.inc\\n\"; class SaoProbe {}");
set_include_path($dir);

// a file already included is skipped, a file that declares nothing does not stop the walk
include "$dir/saoprobe.inc";
spl_autoload("SaoProbe", ".inc,,.php.inc,.never");
var_dump(class_exists("SaoProbe", false));

// one leading backslash is dropped; nothing runs twice
file_put_contents("$dir/saoother.inc", "<?php echo \"ran other\\n\"; class SaoOther {}");
spl_autoload("\\SaoOther", ".inc");
var_dump(class_exists("SaoOther", false));
spl_autoload("SaoOther", ".inc");

// an empty list tries nothing
spl_autoload("Nope", "");

foreach (["saoprobe.inc", "saoprobe", "saoprobe.php.inc", "saoother.inc"] as $f) {
    unlink("$dir/$f");
}
rmdir($dir);
echo "done\n";
--EXPECT--
ran .inc
ran bare
ran .php.inc
bool(true)
ran other
bool(true)
done
