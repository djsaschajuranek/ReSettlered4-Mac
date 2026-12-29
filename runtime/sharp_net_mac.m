/* The small network behind sharp_pixels (Real-ESRGAN's animevideov3, 16 convolutions of 64 channels): a tile
 * of RGB in, the same tile four times as large out. On the Neural Engine where there is one, by Core ML: it
 * is as fast there, and new pictures come all through a game. On the graphics card, by MPSGraph, they took
 * more of it than the game's own drawing did. */
#import <CoreML/CoreML.h>
#import <Foundation/Foundation.h>
#import <MetalPerformanceShadersGraph/MetalPerformanceShadersGraph.h>

#include "sharp.h"

/* rt.h does not go with the system's own thread_create */
void fatal(const char *fmt, ...);

#define CONVS 18
#define CHANNELS 64

extern const unsigned char sharp_weights[];
extern const unsigned long sharp_weights_size;

/* one graph per tile size: MPSGraph compiles for a fixed shape */
static const int sizes[] = {64, 96, 128, 192, 288};
#define SIZES (int)(sizeof sizes / sizeof *sizes)
static struct {
    MPSGraph *graph;
    MPSGraphTensor *in, *out;
} nets[SIZES];
static id<MTLCommandQueue> queue;
static MPSGraphDevice *device;

static MPSGraphTensor *constant(MPSGraph *g, size_t *at, NSArray<NSNumber *> *shape)
{
    size_t n = 1;
    for (NSNumber *d in shape)
        n *= d.unsignedLongValue;
    NSData *data = [NSData dataWithBytesNoCopy:(void *)(sharp_weights + *at) length:n * 2 freeWhenDone:NO];
    *at += n * 2;
    return [g constantWithData:data shape:shape dataType:MPSDataTypeFloat16];
}

static void build(int i)
{
    MPSGraph *g = [MPSGraph new];
    NSNumber *s = @(sizes[i]);
    size_t at = 0;
    MPSGraphTensor *in = [g placeholderWithShape:@[@1, @3, s, s] dataType:MPSDataTypeFloat16 name:nil], *x = in;
    MPSGraphConvolution2DOpDescriptor *d =
        [MPSGraphConvolution2DOpDescriptor descriptorWithStrideInX:1 strideInY:1 dilationRateInX:1 dilationRateInY:1
                                                            groups:1 paddingStyle:MPSGraphPaddingStyleTF_SAME
                                                        dataLayout:MPSGraphTensorNamedDataLayoutNCHW
                                                     weightsLayout:MPSGraphTensorNamedDataLayoutOIHW];
    for (int c = 0; c < CONVS; c++) {
        int from = c ? CHANNELS : 3, to = c < CONVS - 1 ? CHANNELS : 48;
        MPSGraphTensor *w = constant(g, &at, @[@(to), @(from), @3, @3]), *b = constant(g, &at, @[@1, @(to), @1, @1]);
        x = [g convolution2DWithSourceTensor:x weightsTensor:w descriptor:d name:nil];
        x = [g additionWithPrimaryTensor:x secondaryTensor:b name:nil];
        if (c < CONVS - 1)
            x = [g leakyReLUWithTensor:x alphaTensor:constant(g, &at, @[@1, @(CHANNELS), @1, @1]) name:nil];
    }
    if (at != sharp_weights_size)
        fatal("sharp_pixels: %zu bytes of weights used, %lu there", at, sharp_weights_size);
    x = [g depthToSpace2DTensor:x widthAxis:3 heightAxis:2 depthAxis:1 blockSize:4 usePixelShuffleOrder:YES name:nil];
    MPSGraphTensor *big = [g resizeTensor:in size:@[@(sizes[i] * 4), @(sizes[i] * 4)] mode:MPSGraphResizeNearest
                             centerResult:YES alignCorners:NO layout:MPSGraphTensorNamedDataLayoutNCHW name:nil];
    nets[i].graph = g;
    nets[i].in = in;
    nets[i].out = [g additionWithPrimaryTensor:x secondaryTensor:big name:nil];
}

/* ---- Core ML: it takes a model only as a file, in its protobuf format (Model.proto, NeuralNetwork.proto) ---- */

static MLModel *engine[SIZES];
static bool use_engine;

static void number(NSMutableData *d, uint64_t v)
{
    do {
        uint8_t b = (uint8_t)((v & 127) | (v > 127 ? 128 : 0));
        [d appendBytes:&b length:1];
    } while (v >>= 7);
}
static void put(NSMutableData *d, int field, uint64_t v) { number(d, (uint64_t)field << 3), number(d, v); }
static void put_data(NSMutableData *d, int field, NSData *v)
{
    number(d, (uint64_t)field << 3 | 2), number(d, v.length);
    [d appendData:v];
}
static void put_name(NSMutableData *d, int field, NSString *v) { put_data(d, field, [v dataUsingEncoding:NSUTF8StringEncoding]); }

static NSData *half_floats(size_t *at, size_t n)
{
    NSMutableData *d = [NSMutableData new];
    put_data(d, 2, [NSData dataWithBytesNoCopy:(void *)(sharp_weights + *at) length:n * 2 freeWhenDone:NO]);
    *at += n * 2;
    return d;
}

static void layer(NSMutableData *net, NSString *name, NSArray<NSString *> *from, int kind, NSData *what)
{
    NSMutableData *l = [NSMutableData new];
    put_name(l, 1, name);
    for (NSString *f in from)
        put_name(l, 2, f);
    put_name(l, 3, name);
    put_data(l, kind, what);
    put_data(net, 1, l);
}

static NSData *feature(NSString *name, const int shape[4])
{
    NSMutableData *a = [NSMutableData new], *t = [NSMutableData new], *f = [NSMutableData new];
    for (int i = 0; i < 4; i++)
        put(a, 1, (uint64_t)shape[i]);
    put(a, 2, 65552);           /* FLOAT16 */
    put_data(t, 5, a);
    put_name(f, 1, name), put_data(f, 3, t);
    return f;
}

static NSData *model_file(int side)
{
    enum { CONVOLUTION = 100, ACTIVATION = 130, UPSAMPLE = 210, ADD = 230, REORGANIZE = 345 };
    NSMutableData *net = [NSMutableData new], *about = [NSMutableData new], *m = [NSMutableData new];
    NSString *x = @"in";
    size_t at = 0;
    for (int c = 0; c < CONVS; c++) {
        size_t from = c ? CHANNELS : 3, to = c < CONVS - 1 ? CHANNELS : 48;
        NSMutableData *p = [NSMutableData new];
        put(p, 1, to), put(p, 2, from), put(p, 10, 1);
        for (int field = 20; field <= 40; field += 10)          /* kernel, stride, dilation */
            put(p, field, field == 20 ? 3 : 1), put(p, field, field == 20 ? 3 : 1);
        put_data(p, 51, [NSData data]);                         /* same size out as in */
        put(p, 70, 1);
        put_data(p, 90, half_floats(&at, to * from * 9));
        put_data(p, 91, half_floats(&at, to));
        NSString *name = [NSString stringWithFormat:@"c%d", c];
        layer(net, name, @[x], CONVOLUTION, p);
        x = name;
        if (c < CONVS - 1) {
            NSMutableData *slope = [NSMutableData new], *a = [NSMutableData new];
            put_data(slope, 1, half_floats(&at, CHANNELS));
            put_data(a, 25, slope);
            layer(net, name = [NSString stringWithFormat:@"r%d", c], @[x], ACTIVATION, a);
            x = name;
        }
    }
    NSMutableData *shuffle = [NSMutableData new], *big = [NSMutableData new];
    put(shuffle, 1, 2), put(shuffle, 2, 4);                     /* PIXEL_SHUFFLE */
    put(big, 1, 4), put(big, 1, 4);
    layer(net, @"d", @[x], REORGANIZE, shuffle);
    layer(net, @"u", @[@"in"], UPSAMPLE, big);
    layer(net, @"out", @[@"d", @"u"], ADD, [NSData data]);
    put(net, 5, 1);                                             /* shapes as they are */
    put_data(about, 1, feature(@"in", (int[4]){1, 3, side, side}));
    put_data(about, 10, feature(@"out", (int[4]){1, 3, side * 4, side * 4}));
    put(m, 1, 7), put_data(m, 2, about), put_data(m, 500, net);
    return m;
}

static MLModel *engine_model(int side)
{
    NSError *e = nil;
    NSString *name = [NSString stringWithFormat:@"%@-%d.mlmodel", NSUUID.UUID.UUIDString, side];
    NSURL *file = [NSURL fileURLWithPath:[NSTemporaryDirectory() stringByAppendingPathComponent:name]];
    if (![model_file(side) writeToURL:file options:0 error:&e])
        return nil;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"    /* its successor only answers in a block */
    NSURL *made = [MLModel compileModelAtURL:file error:&e];
#pragma clang diagnostic pop
    [NSFileManager.defaultManager removeItemAtURL:file error:nil];
    if (!made)
        return nil;
    MLModelConfiguration *c = [MLModelConfiguration new];
    c.computeUnits = MLComputeUnitsCPUAndNeuralEngine;
    MLModel *m = [MLModel modelWithContentsOfURL:made configuration:c error:&e];
    [NSFileManager.defaultManager removeItemAtURL:made error:nil];
    return m;
}

static bool engine_there(void)
{
    if (@available(macOS 14.0, *))
        for (id d in MLAllComputeDevices())
            if ([d isKindOfClass:MLNeuralEngineComputeDevice.class])
                return true;
    return false;
}

static bool engine_run(const _Float16 *in, _Float16 *out, int i)
{
    if (!engine[i] && !(engine[i] = engine_model(sizes[i])))
        return false;
    NSError *e = nil;
    NSNumber *s = @(sizes[i]), *big = @(sizes[i] * 4);
    MLMultiArray *a = [[MLMultiArray alloc] initWithDataPointer:(void *)in shape:@[@1, @3, s, s] dataType:MLMultiArrayDataTypeFloat16
                                                        strides:@[@(sizes[i] * sizes[i] * 3), @(sizes[i] * sizes[i]), s, @1] deallocator:nil error:&e];
    MLMultiArray *o = [[MLMultiArray alloc] initWithDataPointer:out shape:@[@1, @3, big, big] dataType:MLMultiArrayDataTypeFloat16
                                                        strides:@[@(sizes[i] * sizes[i] * 48), @(sizes[i] * sizes[i] * 16), big, @1] deallocator:nil error:&e];
    MLPredictionOptions *how = [MLPredictionOptions new];
    how.outputBackings = @{@"out": o};
    id<MLFeatureProvider> f = [[MLDictionaryFeatureProvider alloc] initWithDictionary:@{@"in": a} error:&e];
    id<MLFeatureProvider> r = f ? [engine[i] predictionFromFeatures:f options:how error:&e] : nil;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    return [r featureValueForName:@"out"].multiArrayValue.dataPointer == out;
#pragma clang diagnostic pop
}

int sharp_net_size(int need)
{
    for (int i = 0; i < SIZES; i++)
        if (sizes[i] >= need)
            return sizes[i];
    return 0;
}

bool sharp_net_open(void)
{
    id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
    if (!dev || !(queue = [dev newCommandQueue]))
        return false;
    device = [MPSGraphDevice deviceWithMTLDevice:dev];
    use_engine = engine_there();
    return true;
}

bool sharp_net_run(const _Float16 *in, _Float16 *out, int size)
{
    @autoreleasepool {
        int i = 0;
        while (sizes[i] != size)
            i++;
        if (use_engine && engine_run(in, out, i))
            return true;
        use_engine = false;
        if (!nets[i].graph)
            build(i);
        NSNumber *s = @(size);
        NSData *data = [NSData dataWithBytesNoCopy:(void *)in length:(size_t)size * size * 6 freeWhenDone:NO];
        MPSGraphTensorData *td = [[MPSGraphTensorData alloc] initWithDevice:device data:data shape:@[@1, @3, s, s]
                                                                   dataType:MPSDataTypeFloat16];
        NSDictionary *r = [nets[i].graph runWithMTLCommandQueue:queue feeds:@{nets[i].in: td}
                                                  targetTensors:@[nets[i].out] targetOperations:nil];
        MPSGraphTensorData *o = r[nets[i].out];
        if (!o)
            return false;
        [[o mpsndarray] readBytes:out strideBytes:nil];
        return true;
    }
}
