/*
   Copyright (c) 2016, The Linux Foundation. All rights reserved.
   Copyright (c) 2017-2026, The LineageOS Project. All rights reserved.

   Redistribution and use in source and binary forms, with or without
   modification, are permitted provided that the following conditions are
   met:
    * Redistributions of source code must retain the above copyright
      notice, this list of conditions and the following disclaimer.
    * Redistributions in binary form must reproduce the above
      copyright notice, this list of conditions and the following
      disclaimer in the documentation and/or other materials provided
      with the distribution.
    * Neither the name of The Linux Foundation nor the names of its
      contributors may be used to endorse or promote products derived
      from this software without specific prior written permission.

   THIS SOFTWARE IS PROVIDED "AS IS" AND ANY EXPRESS OR IMPLIED
   WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
   MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NON-INFRINGEMENT
   ARE DISCLAIMED.  IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS
   BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
   CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
   SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR
   BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
   WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE
   OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN
   IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#define _REALLY_INCLUDE_SYS__SYSTEM_PROPERTIES_H_
#include <sys/_system_properties.h>

#include <android-base/logging.h>
#include <android-base/strings.h>
#include <android-base/properties.h>

using android::base::GetProperty;

// copied from build/tools/releasetools/ota_from_target_files.py
// but with "." at the end and empty entry
std::vector<std::string> ro_product_props_default_source_order = {
    "",
    "product.",
    "odm.",
    "odm_dlkm.",
    "vendor.",
    "vendor_dlkm.",
    "system.",
    "system_ext.",
};

std::vector<std::string> ro_build_props_default_source_order = {
    "",
    "bootimage.",
    "odm.",
    "odm_dlkm.",
    "product.",
    "system.",
    "system_ext.",
    "vendor.",
    "vendor_dlkm.",
};

void property_override(char const prop[], char const value[], bool add)
{
    auto pi = (prop_info *) __system_property_find(prop);

    if (pi != nullptr) {
        __system_property_update(pi, value, strlen(value));
    } else if (add) {
        __system_property_add(prop, strlen(prop), value, strlen(value));
    }
}

void set_ro_product_prop(char const prop[], char const value[])
{
    for (const auto &source : ro_product_props_default_source_order) {
        auto prop_name = "ro.product." + source + prop;
        property_override(prop_name.c_str(), value, false);
    }
}

void set_ro_build_prop(char const prop[], char const value[])
{
    for (const auto &source : ro_build_props_default_source_order) {
        auto prop_name = "ro." + source + "build." + prop;
        property_override(prop_name.c_str(), value, false);
    }
}

void set_variant_props(char const model[], char const device[], char const name[],
                       char const desc[], char const fingerprint[])
{
    property_override("ro.build.description", desc, false);
    set_ro_build_prop("fingerprint", fingerprint);
    set_ro_product_prop("model", model);
    set_ro_product_prop("device", device);
    set_ro_product_prop("name", name);
    property_override("ro.build.product", device, false);
}

void vendor_load_properties()
{
    std::string bootloader = GetProperty("ro.bootloader", "");
    if (bootloader.find("J710FQ") == 0) {
        /* SM-J710FQ */
        set_variant_props("SM-J710FQ", "j7xelte", "j7xeltetur",
                          "j7xeltetur-user 8.1.0 M1AJQ J710FQXXU3CSG1 release-keys",
                          "samsung/j7xeltetur/j7xelte:8.1.0/M1AJQ/J710FQXXU3CSG1:user/release-keys");
    } else if (bootloader.find("J710F") == 0) {
        /* SM-J710F */
        set_variant_props("SM-J710F", "j7xelte", "j7xeltexx",
                          "j7xeltexx-user 8.1.0 M1AJQ J710FXXU6CZC2 release-keys",
                          "samsung/j7xeltexx/j7xelte:8.1.0/M1AJQ/J710FXXU6CZC2:user/release-keys");
    } else if (bootloader.find("J710GN") == 0) {
        /* SM-J710GN */
        set_variant_props("SM-J710GN", "j7xelte", "j7xeltedx",
                          "j7xeltedx-user 8.1.0 M1AJQ J710GNDXS4CTJ1 release-keys",
                          "samsung/j7xeltedx/j7xelte:8.1.0/M1AJQ/J710GNDXS4CTJ1:user/release-keys");
    } else if (bootloader.find("J710K") == 0) {
        /* SM-J710K */
        set_variant_props("SM-J710K", "j7xeltektt", "j7xeltektt",
                          "j7xeltektt-user 8.1.0 M1AJQ J710KKKS1CTJ1 release-keys",
                          "samsung/j7xeltektt/j7xeltektt:8.1.0/M1AJQ/J710KKKS1CTJ1:user/release-keys");
    } else if (bootloader.find("J710MN") == 0) {
        /* SM-J710MN */
        set_variant_props("SM-J710MN", "j7xelte", "j7xelteub",
                          "j7xelteub-user 8.1.0 M1AJQ J710MNUBS4CTF2 release-keys",
                          "samsung/j7xelteub/j7xelte:8.1.0/M1AJQ/J710MNUBS4CTF2:user/release-keys");
    } else if (bootloader.find("J701MT") == 0) {
        /* SM-J701MT */
        set_variant_props("SM-J701MT", "j7velte", "j7veltedtvvj",
                          "j7veltedtvvj-user 9 PPR1.180610.011 J701MTVJUBCUF2 release-keys",
                          "samsung/j7veltedtvvj/j7velte:9/PPR1.180610.011/J701MTVJUBCUF2:user/release-keys");
    } else if (bootloader.find("J701M") == 0) {
        /* SM-J701M */
        set_variant_props("SM-J701M", "j7velte", "j7velteub",
                          "j7velteub-user 9 PPR1.180610.011 J701MUBUBCZC2 release-keys",
                          "samsung/j7velteub/j7velte:9/PPR1.180610.011/J701MUBUBCZC2:user/release-keys");
    } else if (bootloader.find("J701F") == 0) {
        /* SM-J701F */
        set_variant_props("SM-J701F", "j7velte", "j7veltedx",
                          "j7veltedx-user 9 PPR1.180610.011 J701FXXUACUH1 release-keys",
                          "samsung/j7veltedx/j7velte:9/PPR1.180610.011/J701FXXUACUH1:user/release-keys");
    } else if (bootloader.find("G610M") == 0) {
        /* SM-G610M */
        set_variant_props("SM-G610M", "on7xelte", "on7xelteub",
                          "on7xelteub-user 8.1.0 M1AJQ G610MUBS8CTH4 release-keys",
                          "samsung/on7xelteub/on7xelte:8.1.0/M1AJQ/G610MUBS8CTH4:user/release-keys");
    } else if (bootloader.find("G610F") == 0) {
        /* SM-G610F */
        set_variant_props("SM-G610F", "on7xelte", "on7xeltedd",
                          "on7xeltedd-user 8.1.0 M1AJQ G610FDDU1CTG2 release-keys",
                          "samsung/on7xeltedd/on7xelte:8.1.0/M1AJQ/G610FDDU1CTG2:user/release-keys");
        property_override("ro.boot.camera.front_flash", "false", true);
        property_override("ro.boot.led_notification", "true", true);
    } else if (bootloader.find("G610K") == 0) {
        /* SM-G610K */
        set_variant_props("SM-G610K", "on7xeltektt", "on7xeltektt",
                          "on7xeltektt-user 8.1.0 M1AJQ G610KKKU2CTI1 release-keys",
                          "samsung/on7xeltektt/on7xeltektt:8.1.0/M1AJQ/G610KKKU2CTI1:user/release-keys");
        property_override("ro.boot.camera.front_flash", "false", true);
        property_override("ro.boot.led_notification", "true", true);
    } else if (bootloader.find("G610L") == 0) {
        /* SM-G610L */
        set_variant_props("SM-G610L", "on7xeltelgt", "on7xeltelgt",
                          "on7xeltelgt-user 8.1.0 M1AJQ G610LKLU2CTI1 release-keys",
                          "samsung/on7xeltelgt/on7xeltelgt:8.1.0/M1AJQ/G610LKLU2CTI1:user/release-keys");
        property_override("ro.boot.camera.front_flash", "false", true);
        property_override("ro.boot.led_notification", "true", true);
    } else if (bootloader.find("G610S") == 0) {
        /* SM-G610S */
        set_variant_props("SM-G610S", "on7xelteskt", "on7xelteskt",
                          "on7xelteskt-user 8.1.0 M1AJQ G610SKSU2CTI1 release-keys",
                          "samsung/on7xelteskt/on7xelteskt:8.1.0/M1AJQ/G610SKSU2CTI1:user/release-keys");
        property_override("ro.boot.camera.front_flash", "false", true);
        property_override("ro.boot.led_notification", "true", true);
    } else if (bootloader.find("G610Y") == 0) {
        /* SM-G610Y */
        set_variant_props("SM-G610Y", "on7xelte", "on7xeltezt",
                          "on7xeltezt-user 7.0 NRD90M G610YZTU2BRK1 release-keys",
                          "samsung/on7xeltezt/on7xelte:7.0/NRD90M/G610YZTU2BRK1:user/release-keys");
        property_override("ro.boot.camera.front_flash", "false", true);
        property_override("ro.boot.led_notification", "true", true);
    } else if (bootloader.find("G611FF") == 0) {
        /* SM-G611FF */
        set_variant_props("SM-G611FF", "on7xreflteins", "on7xreflteins",
                          "on7xreflteins-user 9 PPR1.180610.011 G611FFDDS5CUI1 release-keys",
                          "samsung/on7xreflteins/on7xreflteins:9/PPR1.180610.011/G611FFDDS5CUI1:user/release-keys");
        property_override("ro.boot.camera.front_flash", "false", true);
        property_override("ro.boot.led_notification", "true", true);
    } else if (bootloader.find("G611F") == 0) {
        /* SM-G611F */
        set_variant_props("SM-G611F", "on7xreflte", "on7xrefltedd",
                          "on7xrefltedd-user 9 PPR1.180610.011 G611FXXS3CTL1 release-keys",
                          "samsung/on7xrefltedd/on7xreflte:9/PPR1.180610.011/G611FXXS3CTL1:user/release-keys");
        property_override("ro.boot.camera.front_flash", "false", true);
        property_override("ro.boot.led_notification", "true", true);
    } else if (bootloader.find("G611MT") == 0) {
        /* SM-G611MT */
        set_variant_props("SM-G611MT", "on7xreflte", "on7xrefltedtvvj",
                          "on7xrefltedtvvj-user 9 PPR1.180610.011 G611MTVJS8CUG1 release-keys",
                          "samsung/on7xrefltedtvvj/on7xreflte:9/PPR1.180610.011/G611MTVJS8CUG1:user/release-keys");
    } else if (bootloader.find("G611M") == 0) {
        /* SM-G611M */
        set_variant_props("SM-G611M", "on7xreflte", "on7xreflteub",
                          "on7xreflteub-user 9 PPR1.180610.011 G611MUBSACUG1 release-keys",
                          "samsung/on7xreflteub/on7xreflte:9/PPR1.180610.011/G611MUBSACUG1:user/release-keys");
    } else if (bootloader.find("G611K") == 0) {
        /* SM-G611K */
        set_variant_props("SM-G611K", "on7xrefltektt", "on7xrefltektt",
                          "on7xrefltektt-user 9 PPR1.180610.011 G611KKKU3CUD2 release-keys",
                          "samsung/on7xrefltektt/on7xrefltektt:9/PPR1.180610.011/G611KKKU3CUD2:user/release-keys");
        property_override("ro.boot.camera.front_flash", "false", true);
        property_override("ro.boot.led_notification", "true", true);
    } else if (bootloader.find("G611L") == 0) {
        /* SM-G611L */
        set_variant_props("SM-G611L", "on7xrefltelgt", "on7xrefltelgt",
                          "on7xrefltelgt-user 9 PPR1.180610.011 G611LKLU3CUD2 release-keys",
                          "samsung/on7xrefltelgt/on7xrefltelgt:9/PPR1.180610.011/G611LKLU3CUD2:user/release-keys");
        property_override("ro.boot.camera.front_flash", "false", true);
        property_override("ro.boot.led_notification", "true", true);
    } else if (bootloader.find("G611S") == 0) {
        /* SM-G611S */
        set_variant_props("SM-G611S", "on7xreflteskt", "on7xreflteskt",
                          "on7xreflteskt-user 9 PPR1.180610.011 G611SKSU3CUD2 release-keys",
                          "samsung/on7xreflteskt/on7xreflteskt:9/PPR1.180610.011/G611SKSU3CUD2:user/release-keys");
        property_override("ro.boot.camera.front_flash", "false", true);
        property_override("ro.boot.led_notification", "true", true);
    } else {
        /* J710F if not found */
        set_variant_props("SM-J710F", "j7xelte", "j7xeltexx",
                          "j7xeltexx-user 8.1.0 M1AJQ J710FXXU6CZC2 release-keys",
                          "samsung/j7xeltexx/j7xelte:8.1.0/M1AJQ/J710FXXU6CZC2:user/release-keys");
    }

    LOG(INFO) << "Found bootloader id " << bootloader <<  ", setting build properties" << std::endl;
}
