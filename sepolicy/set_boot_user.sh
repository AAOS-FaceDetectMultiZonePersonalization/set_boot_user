#!/system/bin/sh

# 1. Compile and load policy
checkmodule -M -m -o set_boot_user.mod set_boot_user.te || exit 1
semodule_package -o set_boot_user.pp -m set_boot_user.mod || exit 1
semodule -i set_boot_user.pp || exit 1

# 2. Set file contexts
restorecon -F /vendor/bin/set_boot_user
restorecon -F /data/system/users/userlist.xml
chcon u:object_r:userlist_xml_file:s0 /data/system/users/userlist.xml

# 3. Verify contexts
echo "Current contexts:"
ls -lZ /vendor/bin/set_boot_user /data/system/users/userlist.xml

# 4. Check for denials
echo "Checking for denials:"
dmesg | grep avc || true
logcat -b all -d | grep 'avc: denied' || true

