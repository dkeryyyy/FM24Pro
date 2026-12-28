#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static const char fm24_phase_archive_tactics[] = "/tactics";
/* Mac spelling only. Explicit strings, no lookup and no HOME default. */
static bool tactics_path(char *out,size_t out_size,const char *directory,int argc,const char *const argv[]){
    if (!out || !out_size) {
        return false;
    }
    out[0] = '\0';
    if(directory){
            size_t length = strlen(directory);
            while (length && directory[length - 1] == '/') {
                --length;
            }
            const size_t suffix_length = sizeof fm24_phase_archive_tactics - 1;
            if (directory[0] == '/' && length >= suffix_length && length < out_size &&
                memcmp(directory + length - suffix_length, fm24_phase_archive_tactics,
                       suffix_length) == 0) {
                memcpy(out, directory, length);
                out[length] = '\0';
            }
        if(*out)return true;
    }
    const char option[] = "--user_data_location";
    const size_t option_length = sizeof option - 1;
    const char *location = NULL;
    for (int index = 1; argv && index < argc; ++index) {
        const char *argument = argv[index];
        if (strncmp(argument, option, option_length) != 0) {
            continue;
        }
        if (argument[option_length] == '=') {
            location = argument + option_length + 1;
        } else if (argument[option_length] == '\0' && index + 1 < argc) {
            location = argv[++index];
        }
    }

    const char *suffix = fm24_phase_archive_tactics;
    if(!location)return false;
    if (!location || *location != '/') {
        return false;
    }

    size_t length = strlen(location);
    while (length && location[length - 1] == '/') {
        --length;
    }
    const size_t suffix_length = strlen(suffix);
    if (length >= out_size || suffix_length >= out_size - length) {
        return false;
    }
    memcpy(out, location, length);
    memcpy(out + length, suffix, suffix_length + 1);
    return true;
}
static bool tactic_name(const char *absolute_path){
    if(!absolute_path||*absolute_path!='/')return false;
    const char *file = strrchr(absolute_path, '/');
    const size_t directory_suffix = sizeof fm24_phase_archive_tactics - 1;
    if ((size_t)(file - absolute_path) < directory_suffix ||
        memcmp(file - directory_suffix, fm24_phase_archive_tactics, directory_suffix) != 0) {
        return false;
    }
    ++file;
    const size_t length = strlen(file);
    if (length <= 4 || strcmp(file + length - 4, ".tac") != 0 || length > INT32_MAX) {
        return false;
    }
    return true;
}
