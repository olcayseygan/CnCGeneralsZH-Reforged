#include "test_harness.h"
#include "ffvertex.h"
#include "engineshader.h"
#include "sdl3target.h"
#include "sdl3shadercompile.h"
#include "Platform/WaterFftSampling.h"
#include "Platform/WaterWaveSumShader.h"
#include "Platform/WaterGridWave.h"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <sstream>
TEST(heading_shader_stages_compile_and_disabled_path_has_no_field_binding) {
    for(bool heading:{false,true}) {
        VertexPipelineDescription description={};description.FVF=0x252;description.StageCount=4;
        for(unsigned i=0;i<4;++i)description.Stages[i].TextureCoordinateIndex=i<2?i:0;
        std::string vertex,pixel;PixelPipelineDescription pipeline={};
        CHECK(VertexShader_Generate(description,VERTEX_SHADER_TARGET_D3D11,vertex));
        CHECK(WaterFftSampling::WrapVertex(vertex,true,heading));CHECK(SDL3_Shader_Retarget(vertex,true));
        CHECK(EngineShader_Pixel_Program(ENGINE_SHADER_WATER_TRAPEZOID,pipeline,pixel,COMBINER_SHADER_TARGET_SDL3_GPU,heading));
        CHECK((vertex.find("FftHeadingTexture")!=std::string::npos)==heading);
        CHECK((pixel.find("FftHeadingTexture")!=std::string::npos)==heading);
        for(bool isVertex:{true,false}) {
            std::vector<unsigned char> spirv;std::string log,msl;
            const bool compiled=SDL3_Compile_HLSL_To_SPIRV(isVertex?vertex:pixel,isVertex,spirv,log);
            if(!compiled)std::printf("heading=%d vertex=%d: %s\n",heading,isVertex,log.c_str());
            CHECK(compiled);if(!compiled)continue;
            unsigned samplers=0,buffers=0;SDL3_Shader_Slots(spirv,isVertex,samplers,buffers);
            CHECK_EQ(samplers,isVertex?(heading?5u:4u):(heading?16u:15u));CHECK_EQ(buffers,isVertex?2u:4u);
            CHECK(SDL3_Translate_SPIRV_To_MSL(spirv,isVertex,msl,log));
        }
    }
}
TEST(wave_sum_source_compiles_in_a_vertex_shader_and_translates) {
    std::string source=WaterWaveSum::ShaderSource();
    source+=R"HLSL(
struct Input { float4 Position : TEXCOORD0; float3 Offshore : TEXCOORD1; };
float4 main(Input input) : SV_Position {
    float3 wave=waterGridWave(input.Position.x,input.Position.y,input.Position.z,input.Offshore,input.Position.w);
    return float4(wave,1);
}
)HLSL";
    std::vector<unsigned char> spirv;std::string log,msl;
    const bool compiled=SDL3_Compile_HLSL_To_SPIRV(source,true,spirv,log);
    if(!compiled)std::printf("%s\n",log.c_str());
    CHECK(compiled);if(!compiled)return;
    CHECK(SDL3_Translate_SPIRV_To_MSL(spirv,true,msl,log));
}
TEST(grid_wave_statistics_count_every_patch_draw_and_latch_the_first_refusal) {
    WaterGridWave::DrawStats stats;
    CHECK(!stats.Latched());
    CHECK_EQ(stats.Report(),std::string("PosixDevice9:   drawn with the grid wave vertex program: 0\n"
        "PosixDevice9:   Modern water grid draws with another vertex program: 0\n"
        "PosixDevice9:   Modern water patch draws with CPU-filled vertices (grid, river or projected): 0\n"));
    stats.Count(true);stats.Count(true);stats.Count(false);
    stats.CountCpu();stats.CountCpu();stats.CountCpu();
    stats.Refused("first");stats.Refused("second");
    CHECK(stats.Latched());
    CHECK_EQ(stats.Report(),std::string("PosixDevice9:   drawn with the grid wave vertex program: 2\n"
        "PosixDevice9:   Modern water grid draws with another vertex program: 1\n"
        "PosixDevice9:   Modern water patch draws with CPU-filled vertices (grid, river or projected): 3\n"
        "PosixDevice9:   grid wave vertex program refused: first\n"));
    WaterGridWave::DrawStats unexplained;
    unexplained.Refused("");
    CHECK(unexplained.Latched());
}

// location to "type semantic", from the user() attributes SPIRV-Cross writes on stage outputs and inputs
static std::map<int,std::string> stage_interface(const std::string &msl) {
    std::map<int,std::string> result;
    std::istringstream lines(msl);
    std::string line;
    while(std::getline(lines,line)) {
        const size_t at=line.find("[[user(locn");
        if(at==std::string::npos) continue;
        std::istringstream words(line);
        std::string type,name;
        words>>type>>name;
        result[std::atoi(line.c_str()+at+11)]=type+" "+name.substr(name.rfind('_')+1);
    }
    return result;
}

TEST(grid_wave_wrapper_outputs_match_what_the_water_pixel_programs_declare) {
    VertexPipelineDescription description={};description.FVF=WaterGridWave::FixedFormat;description.StageCount=4;
    for(unsigned i=0;i<4;++i)description.Stages[i].TextureCoordinateIndex=i<2?i:0;
    std::string vertex;
    CHECK(VertexShader_Generate(description,VERTEX_SHADER_TARGET_D3D11,vertex));
    CHECK(WaterGridWave::WrapVertex(vertex));CHECK(SDL3_Shader_Retarget(vertex,true));
    CHECK(vertex.find("output.TexCoord2=surface.position.xy;")!=std::string::npos);
    CHECK(vertex.find("output.Specular=float4(0,0,surface.position.z-surface.rest,1);")!=std::string::npos);
    std::vector<unsigned char> spirv;std::string log,msl;
    CHECK(SDL3_Compile_HLSL_To_SPIRV(vertex,true,spirv,log));
    CHECK(SDL3_Translate_SPIRV_To_MSL(spirv,true,msl,log));
    const std::map<int,std::string> outputs=stage_interface(msl);
    for(auto program:{ENGINE_SHADER_WATER_TRAPEZOID,ENGINE_SHADER_WATER_RIVER}) {
        PixelPipelineDescription pipeline={};std::string pixel;
        CHECK(EngineShader_Pixel_Program(program,pipeline,pixel,COMBINER_SHADER_TARGET_SDL3_GPU,false));
        std::vector<unsigned char> code;std::string pixel_msl;
        CHECK(SDL3_Compile_HLSL_To_SPIRV(pixel,false,code,log));
        CHECK(SDL3_Translate_SPIRV_To_MSL(code,false,pixel_msl,log));
        const std::map<int,std::string> inputs=stage_interface(pixel_msl);
        bool reads_position=false;
        for(const auto &input:inputs) {
            const auto found=outputs.find(input.first);
            const bool matches=found!=outputs.end() && found->second==input.second;
            if(!matches)std::printf("program %d location %d: pixel reads %s, vertex writes %s\n",int(program),input.first,
                input.second.c_str(),found==outputs.end()?"nothing":found->second.c_str());
            CHECK(matches);
            reads_position=reads_position || input.second.find("TexCoord2")!=std::string::npos;
        }
        CHECK(reads_position);
    }
}

TEST(grid_wave_wrapper_compiles_translates_and_keeps_the_fixed_program) {
    VertexPipelineDescription description={};description.FVF=WaterGridWave::FixedFormat;description.StageCount=4;
    for(unsigned i=0;i<4;++i)description.Stages[i].TextureCoordinateIndex=i<2?i:0;
    description.Stages[3].TextureCoordinateIndex=3;
    std::string fixed,vertex;
    CHECK(VertexShader_Generate(description,VERTEX_SHADER_TARGET_D3D11,fixed));
    vertex=fixed;
    CHECK(WaterGridWave::WrapVertex(vertex));CHECK(SDL3_Shader_Retarget(vertex,true));
    CHECK(vertex.find("waterGridWave(")!=std::string::npos);
    CHECK(vertex.find("Output output=waterFixedVertex(input);")!=std::string::npos);
    CHECK(vertex.find("waterPhase(")!=std::string::npos);
    CHECK(vertex.find("[[vk::location(6)]] float4 TexCoord2")!=std::string::npos);
    CHECK(vertex.find("[[vk::location(7)]] float4 TexCoord3")!=std::string::npos);
    CHECK(vertex.find("cbuffer WaterGridWaveParameters : register(b1, space1)")!=std::string::npos);
    std::vector<unsigned char> spirv;std::string log,msl;
    const bool compiled=SDL3_Compile_HLSL_To_SPIRV(vertex,true,spirv,log);
    if(!compiled)std::printf("%s\n",log.c_str());
    CHECK(compiled);if(!compiled)return;
    unsigned samplers=0,buffers=0;SDL3_Shader_Slots(spirv,true,samplers,buffers);
    CHECK_EQ(samplers,0u);CHECK_EQ(buffers,2u);
    CHECK(SDL3_Translate_SPIRV_To_MSL(spirv,true,msl,log));

    std::string pretransformed;description.FVF=0x144;
    CHECK(VertexShader_Generate(description,VERTEX_SHADER_TARGET_D3D11,pretransformed));
    CHECK(!WaterGridWave::WrapVertex(pretransformed));
}
