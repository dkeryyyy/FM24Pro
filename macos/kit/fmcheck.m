#import <Foundation/Foundation.h>
#import <CommonCrypto/CommonDigest.h>
#include <mach-o/loader.h>
#include <mach-o/fat.h>
#include <libkern/OSByteOrder.h>
#include <zstd.h>
#include "identity.h"

static void require(BOOL ok, NSString *reason) {
    if (!ok) { fprintf(stderr, "FM24Pro · %s\n", reason.UTF8String); exit(1); }
}
static NSString *path(NSString *base, NSString *leaf) {
    return [base stringByAppendingPathComponent:leaf];
}
static NSData *load(NSString *file) {
    NSData *bytes=[NSData dataWithContentsOfFile:file options:NSDataReadingMappedIfSafe error:nil];
    require(bytes!=nil,[@"读取失败，请检查文件和访问权限  " stringByAppendingString:file.lastPathComponent]);
    return bytes;
}
static NSData *hash(NSData *raw) {
    uint8_t h[CC_SHA256_DIGEST_LENGTH];
    require(raw.length <= UINT32_MAX, @"输入太大");
    CC_SHA256(raw.bytes,(CC_LONG)raw.length,h);
    return [NSData dataWithBytes:h length:sizeof h];
}
static void range(NSData *b, uint64_t start, uint64_t n) {
    require(start<=b.length && n<=b.length-start, @"文件不完整，无法确认游戏构建");
}
static uint32_t number(NSData *b, NSUInteger offset) {
    uint32_t v; range(b,offset,4); memcpy(&v,(const char *)b.bytes+offset,4); return v;
}
static void inspect(NSString *app, NSDictionary *spec, BOOL display) {
    NSDictionary *info=[NSDictionary dictionaryWithContentsOfFile:path(app,@"Contents/Info.plist")];
    require([info[@"CFBundleIdentifier"] isEqual:@"com.sigames.eur.FootballManager2024"] &&
            [info[@"CFBundleShortVersionString"] isEqual:@"24.4.2"] &&
            [info[@"CFBundleVersion"] isEqual:@"2081827"] &&
            [info[@"CFBundleExecutable"] isEqual:@"fm"], @"仅适配 FM24 24.4.2（2081827）Mac 桌面版");
    NSData *b=load(path(app,@"Contents/MacOS/fm"));
    uint64_t base=0,span=b.length;
    if (number(b,0)==FAT_CIGAM) {
        uint32_t count=OSSwapInt32(number(b,4));
        require(count<64,@"无效的游戏程序");
        for (uint32_t i=0;i<count;i++) {
            NSUInteger a=8+i*sizeof(struct fat_arch);
            if (OSSwapInt32(number(b,a))==CPU_TYPE_ARM64) {
                base=OSSwapInt32(number(b,a+8)); span=OSSwapInt32(number(b,a+12)); break;
            }
        }
    }
    range(b,base,span);
    require(number(b,base)==MH_MAGIC_64 && number(b,base+4)==CPU_TYPE_ARM64 &&
            number(b,base+12)==MH_EXECUTE,@"游戏缺少原生 arm64 版本");
    uint32_t count=number(b,base+16);
    require(count<4096,@"无法验证游戏加载信息");
    NSUInteger pos=base+sizeof(struct mach_header_64);
    NSData *uuid=nil,*code=nil;
    for (uint32_t i=0;i<count;i++) {
        uint32_t kind=number(b,pos), n=number(b,pos+4);
        require(n>=8 && pos+n<=base+span,@"无效的 Mach-O 命令");
        if (kind==LC_UUID && n>=24) uuid=[b subdataWithRange:NSMakeRange(pos+8,16)];
        if (kind==LC_SEGMENT_64 && n>=sizeof(struct segment_command_64)) {
            uint32_t num=number(b,pos+64);
            require(sizeof(struct segment_command_64)+num*sizeof(struct section_64)<=n,@"无效的程序段");
            for (uint32_t j=0;j<num;j++) {
                struct section_64 s;
                [b getBytes:&s range:NSMakeRange(pos+sizeof(struct segment_command_64)+j*sizeof s,sizeof s)];
                if (!strncmp(s.segname,"__TEXT",16) && !strncmp(s.sectname,"__text",16)) {
                    require(s.offset<=span && s.size<=span-s.offset,@"无效的程序段大小");
                    code=hash([NSData dataWithBytesNoCopy:(uint8_t*)b.bytes+base+s.offset length:s.size freeWhenDone:NO]);
                }
            }
        }
        pos+=n;
    }
    NSString *ident = uuid ? [[[NSUUID alloc] initWithUUIDBytes:uuid.bytes] UUIDString] : @"未知";
    require([uuid isEqual:spec[@"uuid"]] && [code isEqual:spec[@"code"]],
            [@"此 arm64 程序尚未适配。可在 Issues 提供 UUID  " stringByAppendingString:ident]);
    if (display) printf("FM24 24.4.2（2081827）· arm64 · %s\n",ident.UTF8String);
}
static NSData *decode(NSData *archive, NSDictionary *row) {
    if(!archive) return nil;
    NSUInteger offset=[row[@"offset"] unsignedIntegerValue], length=[row[@"size"] unsignedIntegerValue];
    NSUInteger expanded=[row[@"expanded"] unsignedIntegerValue];
    range(archive,offset,length);
    NSMutableData *out=[NSMutableData dataWithLength:expanded];
    NSUInteger end=offset+length, done=0;
    while(offset<end) {
        uint32_t part=number(archive,offset); offset+=4;
        require(part>0 && offset+part<=end,@"面板资源分块不完整");
        size_t z=ZSTD_decompress((uint8_t*)out.mutableBytes+done,expanded-done,(const uint8_t*)archive.bytes+offset,part);
        require(!ZSTD_isError(z) && z<=expanded-done,@"无法还原原版面板");
        done+=z; offset+=part;
    }
    require(done==expanded,@"原版面板长度不符");
    return out;
}
int main(int argc,char **argv) {
    @autoreleasepool {
        require(argc==6,@"请双击补丁目录里的 .command 文件");
        NSString *mode=@(argv[1]),*game=@(argv[2]),*kit=@(argv[3]),*skin=@(argv[4]),*app=@(argv[5]);
        NSData *delta=load(path(kit,@"ui.delta"));
        require([hash(delta) isEqual:[NSData dataWithBytes:identity length:sizeof identity]],@"界面差异文件受损，请重新解压");
        NSDictionary *spec=[NSPropertyListSerialization propertyListWithData:delta options:0 format:NULL error:nil];
        require([hash(load(path(kit,@"phase.dylib"))) isEqual:spec[@"engine"]],@"后端版本不一致，请重新解压");
        inspect(path(game,@"fm.app"),spec,YES);
        NSMutableDictionary *archives=[NSMutableDictionary dictionary];
        for(NSString *file in spec[@"archives"]) {
            NSData *data=load(path(path(game,@"data/game"),file));
            require([hash(data) isEqual:spec[@"archives"][file]], [@"不匹配的原版界面资源  " stringByAppendingString:file]);
            archives[file]=data;
        }
        if([mode isEqual:@"probe"]) return 0;
        BOOL build=[mode isEqual:@"build"];
        require(build || [mode isEqual:@"verify"],@"未知操作");
        if(!build) inspect(app,spec,NO);
        NSFileManager *fm=NSFileManager.defaultManager;
        ZSTD_DCtx *ctx=ZSTD_createDCtx();
        require(ctx!=NULL,@"内存不足");
        for (NSDictionary *row in spec[@"files"]) {
            NSString *file=path(skin,row[@"path"]);
            if(build) {
                NSData *dict=decode(row[@"archive"]?archives[row[@"archive"]]:nil,row);
                NSData *diff=row[@"patch"];
                NSMutableData *xml=[NSMutableData dataWithLength:[row[@"length"] unsignedIntegerValue]];
                size_t n=ZSTD_decompress_usingDict(ctx,xml.mutableBytes,xml.length,diff.bytes,diff.length,dict.bytes,dict.length);
                require(!ZSTD_isError(n) && n==xml.length && [hash(xml) isEqual:row[@"sha"]],@"界面差异应用失败");
                require([fm createDirectoryAtPath:file.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil] &&
                        [xml writeToFile:file options:NSDataWritingWithoutOverwriting error:nil],@"无法创建新的皮肤文件");
            }
            require([hash(load(file)) isEqual:row[@"sha"]], [@"功能文件校验失败  " stringByAppendingString:row[@"path"]]);
        }
        ZSTD_freeDCtx(ctx);
        printf("FM24Pro 0.1.1 · %lu 个皮肤文件（含 79 个职责动图和 52 个图标文件）及功能库校验通过\n",(unsigned long)[spec[@"files"] count]);
    }
    return 0;
}
