/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2025 RDK Management
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
*/

/**
 * @addtogroup HPK Hardware Porting Kit
 * @{
 *
 */

/**
 * @addtogroup AV_MODULE AV pipeline Module
 * @{
 *
 */

/**
 * @defgroup AV_MODULE_HALTEST AV Module HAL Tests
 * @{
 *
 */

/**
 * @defgroup AV_MODULE_HALTEST_L4 AV Module HAL Tests L4 File
 * @{
 * @parblock
 *
 * ### L4 Test Cases for AV Modules HAL :
 *
 * This module includes Level 4 functional tests (success and failure scenarios).
 * This is to ensure that the API meets the operational requirements of the module across all vendors.
 *
 * **Pre-Conditions:** @n
 * **Dependencies:** None@n
 *
 * @endparblock
 *
 */

/**
 * @file vts_av_l4_tests.c
 *
 */

#include <thread>
#include <chrono>
#include <cstring>
#include <cstdint>

#include <ut.h>
#include <ut_log.h>
#include <ut_kvp_profile.h>
#include <ut_control_plane.h>

#include "vts_player.h"
#include "vts_gstreamer_player.h"
#include "vts_av_l4_init.h"
#include "vts_helper_functions.h"
#include "vts_av_l4_parse_testconfig.h"

#include "vts_audiodecoder.h"
#include "vts_videodecoder.h"
#include "vts_audiosink.h"
#include "vts_videosink.h"
#include "vts_avbuffer.h"
#include "vts_avclock.h"

using namespace std;

typedef struct audioDecoderMetrics
{
    int32_t id;
    int32_t decodedFrames;
    int32_t errorFrames;
    int32_t errorFrames_cb;
    int32_t droppedFrames;
} audioDecoderMetrics_t;

typedef struct audioSinkMetrics
{
    int32_t id;
    int32_t renderLatency;
} audioSinkMetrics_t;

typedef struct videoDecoderMetrics
{
    int32_t id;
    int32_t decodedFrames;
    int32_t errorFrames;
    int32_t errorFrames_cb;
    int32_t droppedFrames;
} videoDecoderMetrics_t;

typedef struct videoSinkMetrics
{
    int32_t id;
    int32_t receivedFrames;
    int32_t presentedFrames;
    int32_t framesDroppedLate;
    int32_t framesDroppedFRC;
    int32_t framesRepeatedFRC;
    int32_t framesRepeatedMiss;
    int32_t underflow;
} videoSinkMetrics_t;

typedef struct avClockMetrics
{
    int32_t id;
    int32_t avSyncAccuracyMs;
    int32_t avResyncCount;
} avClockMetrics_t;

static vtsL4AVTestConfiguration_t gTestConfiguration;
static vtsL4AVStreamConfiguration_t gStreamConfiguration;
static vector<audioDecoderMetrics_t> gAudioDecoderMetrics;
static audioDecoderMetrics_t gActualAudioDecoderMetrics;
static vector<audioSinkMetrics_t> gAudioSinkMetrics;
static vector<videoDecoderMetrics_t> gVideoDecoderMetrics;
static videoDecoderMetrics_t gActualVideoDecoderMetrics;
static vector<videoSinkMetrics_t> gVideoSinkMetrics;
static videoSinkMetrics_t gActualVideoSinkMetrics;
static vector<avClockMetrics_t> gAVClockMetrics;
HeapMetrics gBeforeHeapMetrics, gAfterHeapMetrics;
HeapMetrics gBeforeSecureHeapMetrics, gAfterSecureHeapMetrics;

/* Test class registration with UT_Core */
UT_ADD_TEST_TO_GROUP(VTS_L4_AVMODULE, UT_TESTS_L4)

class VTS_L4_AVMODULE : public UTCore
{
    public:
        VTS_L4_AVMODULE() : UTCore()
        {
            mPlayer = nullptr;
        }

        ~VTS_L4_AVMODULE() override = default;

    public:
        std::unique_ptr<VTSPlayer> mPlayer;
        const char *mModuleName = "AVModule";
        const char *mTestGroup = "L4";
        vector<tuple<IAudioDecoder::Id, sp<IAudioDecoder>, sp<AudioDecoderEventListener>>> mAudioDecoderList;
        vector<tuple<IAudioSink::Id, sp<IAudioSink>, sp<AudioSinkEventListener>>> mAudioSinkList;
        vector<tuple<IVideoDecoder::Id, sp<IVideoDecoder>, sp<VideoDecoderEventListener>>> mVideoDecoderList;
        vector<tuple<IVideoSink::Id, sp<IVideoSink>, sp<VideoSinkEventListener>>> mVideoSinkList;
        vector<tuple<IAVClock::Id, sp<IAVClock>, sp<AVClockEventListener>>> mAVClockList;

    void SetUp() override
    {
        try {
            vector<IAudioDecoder::Id> audioDecoderIds;
            vector<IVideoDecoder::Id> videoDecoderIds;
            vector<IAudioSink::Id> audioSinkIds;
            vector<IVideoSink::Id> videoSinkIds;
            vector<IAVClock::Id> avClockIds;

            //TODO: check if this required
            android::ProcessState::self()->startThreadPool();

            /* Get the Audio decoder IDs */
            AUDIODECODER_MANAGER_GETAUDIODECODERIDS(audioDecoderIds);
            for(const auto& _decoderId: audioDecoderIds)
            {
                sp<IAudioDecoder> audioDecoder;
                sp<AudioDecoderEventListener> eventListener = new AudioDecoderEventListener();

                eventListener->setDecoderID(_decoderId.value);

                /* Get Audio decoder handle */
                AUDIODECODER_MANAGER_GETAUDIODECODER(_decoderId, audioDecoder);

                /* Register events */
                AUDIODECODER_REGISTER_EVENT_SUCCESS(audioDecoder, eventListener);

                mAudioDecoderList.push_back({_decoderId, audioDecoder, eventListener});
            }

            /* Get the Video decoder IDs */
            VIDEODECODER_MANAGER_GETVIDEODECODERIDS(videoDecoderIds);
            for(const auto& _decoderId: videoDecoderIds)
            {
                sp<IVideoDecoder> videoDecoder;
                sp<VideoDecoderEventListener> eventListener = new VideoDecoderEventListener();

                eventListener->setDecoderID(_decoderId.value);

                /* Get Video decoder handle */
                VIDEODECODER_MANAGER_GETVIDEODECODER(_decoderId, videoDecoder);

                /* Register events */
                VIDEODECODER_REGISTER_EVENT_SUCCESS(videoDecoder, eventListener);

                mVideoDecoderList.push_back({_decoderId, videoDecoder, eventListener});
            }

            /* Get the Audio Sink IDs */
            AUDIOSINK_MANAGER_GETAUDIOSINKIDS(audioSinkIds);
            for(const auto& _sinkId: audioSinkIds)
            {
                sp<IAudioSink> audioSink;
                sp<AudioSinkEventListener> eventListener = new AudioSinkEventListener(_sinkId.value);

                /* Get Audio decoder handle */
                AUDIOSINK_MANAGER_GETAUDIOSINK(_sinkId, audioSink);

                /* Register events */
                AUDIOSINK_REGISTER_EVENT_SUCCESS(audioSink, eventListener);

                mAudioSinkList.push_back({_sinkId, audioSink, eventListener});
            }

            /*Get the Video Sink IDs*/
            VIDEOSINK_MANAGER_GETVIDEOSINKIDS(videoSinkIds);
            for(const auto& _sinkId: videoSinkIds)
            {

                sp<IVideoSink> videoSink;
                sp<VideoSinkEventListener> videoSinkEventListener = new VideoSinkEventListener();

                videoSinkEventListener->setSinkID(_sinkId.value);

                /* Get Video Sink handle */
                VIDEOSINK_MANAGER_GETVIDEOSINK(_sinkId, videoSink);

                /* Register events */
                VIDEOSINK_REGISTER_EVENT_SUCCESS(videoSink, videoSinkEventListener);

                mVideoSinkList.push_back({_sinkId, videoSink, videoSinkEventListener});
            }

            /* Get the AV Clock IDs */
            UT_ASSERT_TRUE(gAVClockManagerService != nullptr);
            AVCLOCK_MANAGER_GETAVCLOCKIDS(avClockIds);
            for(const auto& _clockId: avClockIds)
            {
                sp<IAVClock> avClock;
                sp<AVClockEventListener> eventListener = new AVClockEventListener(_clockId.value);
                AVCLOCK_MANAGER_GETAVCLOCK_SUCCESS(_clockId, avClock);
                AVCLOCK_REGISTER_EVENT_SUCCESS(avClock, eventListener);
                mAVClockList.push_back({_clockId, avClock, eventListener});
            }

        } catch (const std::exception& ex) {
            UT_LOG_ERROR("Exception in SetUp(): %s", ex.what());
            UT_ASSERT_TRUE(false);
        } catch (...) {
            UT_LOG_ERROR("Unknown exception in SetUp()");
            UT_ASSERT_TRUE(false);
        }
    }

    void getAudioDecoderMetrics(vector<audioDecoderMetrics_t> &audioDecoderMetrics)
    {
        audioDecoderMetrics.clear();
        for (const auto& [_decoderId, decoderHandle, eventListener] : mAudioDecoderList)
        {
            audioDecoderMetrics_t metrics;

            optional<PropertyValue> propertyValue;
            metrics.decodedFrames = -1;
            metrics.errorFrames = -1;
            metrics.droppedFrames = -1;
            metrics.id = _decoderId.value;

            AUDIODECODER_GET_PROPERTY_SUCCESS(decoderHandle, audiodecoder::Property::METRIC_FRAMES_DECODED, propertyValue);
            if (propertyValue.has_value() && propertyValue->value.has_value())
            {
                metrics.decodedFrames = propertyValue->value->get<PropertyValue::Value::Tag::intValue>();
            }

            AUDIODECODER_GET_PROPERTY_SUCCESS(decoderHandle, audiodecoder::Property::METRIC_DECODE_ERRORS, propertyValue);
            if (propertyValue.has_value() && propertyValue->value.has_value())
            {
                metrics.errorFrames = propertyValue->value->get<PropertyValue::Value::Tag::intValue>();
            }

            AUDIODECODER_GET_PROPERTY_SUCCESS(decoderHandle, audiodecoder::Property::METRIC_FRAMES_DROPPED, propertyValue);
            if (propertyValue.has_value() && propertyValue->value.has_value())
            {
                metrics.droppedFrames = propertyValue->value->get<PropertyValue::Value::Tag::intValue>();
            }
            audioDecoderMetrics.push_back(metrics);
        }
    }
    void getAudioSinkMetrics(vector<audioSinkMetrics_t> &audioSinkMetrics)
    {
        audioSinkMetrics.clear();
        for (const auto& [_sinkId, sinkHandle, eventListener] : mAudioSinkList)
        {
            audioSinkMetrics_t metrics;

            optional<PropertyValue> propertyValue;
            metrics.renderLatency = -1;
            metrics.id = _sinkId.value;

            AUDIOSINK_GET_PROPERTY_SUCCESS(sinkHandle, audiosink::Property::RENDER_LATENCY_NS, propertyValue);
            if (propertyValue.has_value() && propertyValue->value.has_value())
            {
                metrics.renderLatency = propertyValue->value->get<PropertyValue::Value::Tag::intValue>();
            }

            audioSinkMetrics.push_back(metrics);
        }
    }
    void getVideoDecoderMetrics(vector<videoDecoderMetrics_t> &videoDecoderMetrics)
    {
        videoDecoderMetrics.clear();
        for (const auto& [_decoderId, decoderHandle, eventListener] : mVideoDecoderList)
        {
            videoDecoderMetrics_t metrics;

            optional<PropertyValue> propertyValue;
            metrics.decodedFrames = -1;
            metrics.errorFrames = -1;
            metrics.droppedFrames = -1;
            metrics.id = _decoderId.value;

            VIDEODECODER_GETPROPERTY(decoderHandle, videodecoder::Property::METRIC_FRAMES_DECODED, propertyValue);
            if (propertyValue.has_value() && propertyValue->value.has_value())
            {
                metrics.decodedFrames = propertyValue->value->get<PropertyValue::Value::Tag::intValue>();
            }

            VIDEODECODER_GETPROPERTY(decoderHandle, videodecoder::Property::METRIC_DECODE_ERRORS, propertyValue);
            if (propertyValue.has_value() && propertyValue->value.has_value())
            {
                metrics.errorFrames = propertyValue->value->get<PropertyValue::Value::Tag::intValue>();
            }

            VIDEODECODER_GETPROPERTY(decoderHandle, videodecoder::Property::METRIC_FRAMES_DROPPED, propertyValue);
            if (propertyValue.has_value() && propertyValue->value.has_value())
            {
                metrics.droppedFrames = propertyValue->value->get<PropertyValue::Value::Tag::intValue>();
            }
            videoDecoderMetrics.push_back(metrics);
        }
    }
    void getVideoSinkMetrics(vector<videoSinkMetrics_t> &videoSinkMetrics)
    {
        videoSinkMetrics.clear();
        for (const auto& [_sinkId, sinkHandle, eventListener] : mVideoSinkList)
        {
            videoSinkMetrics_t metrics;

            optional<PropertyValue> propertyValue;

            metrics.receivedFrames = -1;
            metrics.presentedFrames = -1;
            metrics.framesDroppedLate = -1;
            metrics.framesDroppedFRC = -1;
            metrics.framesRepeatedFRC = -1;
            metrics.framesRepeatedMiss = -1;
            metrics.underflow = -1;
            metrics.id = _sinkId.value;

            VIDEOSINK_GET_PROPERTY_SUCCESS(sinkHandle, videosink::Property::METRIC_FRAMES_RECEIVED, propertyValue);
            if (propertyValue.has_value() && propertyValue->value.has_value())
            {
                metrics.receivedFrames = propertyValue->value->get<PropertyValue::Value::Tag::intValue>();
            }

            VIDEOSINK_GET_PROPERTY_SUCCESS(sinkHandle, videosink::Property::METRIC_FRAMES_PRESENTED, propertyValue);
            if (propertyValue.has_value() && propertyValue->value.has_value())
            {
                metrics.presentedFrames = propertyValue->value->get<PropertyValue::Value::Tag::intValue>();
            }

            VIDEOSINK_GET_PROPERTY_SUCCESS(sinkHandle, videosink::Property::METRIC_FRAMES_DROPPED_LATE, propertyValue);
            if (propertyValue.has_value() && propertyValue->value.has_value())
            {
                metrics.framesDroppedLate = propertyValue->value->get<PropertyValue::Value::Tag::intValue>();
            }

            VIDEOSINK_GET_PROPERTY_SUCCESS(sinkHandle, videosink::Property::METRIC_FRAMES_DROPPED_FRC, propertyValue);
            if (propertyValue.has_value() && propertyValue->value.has_value())
            {
                metrics.framesDroppedFRC = propertyValue->value->get<PropertyValue::Value::Tag::intValue>();
            }

            VIDEOSINK_GET_PROPERTY_SUCCESS(sinkHandle, videosink::Property::METRIC_FRAMES_REPEATED_FRC, propertyValue);
            if (propertyValue.has_value() && propertyValue->value.has_value())
            {
                metrics.framesRepeatedFRC = propertyValue->value->get<PropertyValue::Value::Tag::intValue>();
            }

            VIDEOSINK_GET_PROPERTY_SUCCESS(sinkHandle, videosink::Property::METRIC_FRAMES_REPEATED_MISSING_FRAME, propertyValue);
            if (propertyValue.has_value() && propertyValue->value.has_value())
            {
                metrics.framesRepeatedMiss = propertyValue->value->get<PropertyValue::Value::Tag::intValue>();
            }
            propertyValue.reset();
            VIDEOSINK_GET_PROPERTY_SUCCESS(sinkHandle, videosink::Property::METRIC_UNDERFLOWED, propertyValue);
            if (propertyValue.has_value() && propertyValue->value.has_value())
            {
                metrics.underflow = propertyValue->value->get<PropertyValue::Value::Tag::intValue>();
            }
            videoSinkMetrics.push_back(metrics);
        }
    }
    void getAVClockMetrics(vector<avClockMetrics_t> &avClockMetrics)
    {
        avClockMetrics.clear();
        for (const auto& [_clockId, clockHandle, eventListener] : mAVClockList)
        {
            avClockMetrics_t metrics;
            optional<PropertyValue> propertyValue;
            metrics.id = _clockId.value;
            metrics.avSyncAccuracyMs = -1;
            metrics.avResyncCount = -1;
            propertyValue.reset();
            AVCLOCK_GET_PROPERTY_SUCCESS(clockHandle, avclock::Property::METRIC_AV_SYNC_ACCURACY_MS, propertyValue);
            if (propertyValue.has_value() && propertyValue->value.has_value())
            {
                metrics.avSyncAccuracyMs = propertyValue->value->get<PropertyValue::Value::Tag::intValue>();
            }
            propertyValue.reset();
            AVCLOCK_GET_PROPERTY_SUCCESS(clockHandle, avclock::Property::METRIC_AV_RESYNC_COUNT, propertyValue);
            if (propertyValue.has_value() && propertyValue->value.has_value())
            {
                metrics.avResyncCount = propertyValue->value->get<PropertyValue::Value::Tag::intValue>();
            }
            avClockMetrics.push_back(metrics);
        }
    }

    void validateAudioDecoderMetrics(int32_t id,
                                     vector<audioDecoderMetrics_t> &audioDecoderMetrics,
                                     audioDecoderMetrics_t &actualMetrics,
                                     bool isTrickMode)
    {
        for (size_t i = 0; i < audioDecoderMetrics.size(); ++i)
        {
            if(audioDecoderMetrics[i].id != id)
                continue;

            if(audioDecoderMetrics[i].decodedFrames != -1)
            {
                if(isTrickMode)
                {
                    UT_ASSERT_TRUE(audioDecoderMetrics[i].decodedFrames > 0);
                }
                else
                {
                    UT_ASSERT_EQUAL(audioDecoderMetrics[i].decodedFrames, static_cast<int32_t>(gStreamConfiguration.numOfAudioFrames));
                }
            }
            else
                {
                    UT_LOG_INFO("Decoded frames metric is not yet implemented by the vendor");
                }

            if(audioDecoderMetrics[i].errorFrames != -1)
            {
                UT_ASSERT_EQUAL(audioDecoderMetrics[i].errorFrames,
                                static_cast<int32_t>(gStreamConfiguration.numOfAudioErrorFrames));
            }
            else
            {
                UT_LOG_INFO("Audio error frames metric is not yet implemented by the vendor");
            }

            if(audioDecoderMetrics[i].droppedFrames != -1)
            {
                if(!isTrickMode)
                {
                    UT_ASSERT_EQUAL(audioDecoderMetrics[i].droppedFrames, 0);
                }
            }
            else
            {
                UT_LOG_INFO("Dropped frames metric is not yet implemented by the vendor");
            }
            break;
        }
    }

    void validateVideoDecoderMetrics(int32_t id,
                                     vector<videoDecoderMetrics_t> &videoDecoderMetrics,
                                     videoDecoderMetrics_t &actualMetrics,
                                     bool isTrickMode)
    {
        for (size_t i = 0; i < videoDecoderMetrics.size(); ++i)
        {
            if(videoDecoderMetrics[i].id != id)
                continue;

            if(videoDecoderMetrics[i].decodedFrames != -1)
            {
                if(isTrickMode)
                {
                    UT_ASSERT_TRUE(videoDecoderMetrics[i].decodedFrames > 0);
                }
                else
                {
                    UT_ASSERT_EQUAL(videoDecoderMetrics[i].decodedFrames,
                                    static_cast<int32_t>(gStreamConfiguration.numOfVideoFrames));
                }
            }
            else
            {
                UT_LOG_INFO("Decoded frames metric is not yet implemented by the vendor");
            }

            if(videoDecoderMetrics[i].errorFrames != -1)
            {
                UT_ASSERT_EQUAL(videoDecoderMetrics[i].errorFrames,
                                static_cast<int32_t>(gStreamConfiguration.numOfVideoErrorFrames));
            }
            else
            {
                UT_LOG_INFO("Error frames metric is not yet implemented by the vendor");
            }

            if(videoDecoderMetrics[i].droppedFrames != -1)
            {
                if(!isTrickMode)
                {
                    UT_ASSERT_EQUAL(videoDecoderMetrics[i].droppedFrames, 0);
                }
            }
            else
            {
                UT_LOG_INFO("Video dropped frames metric is not yet implemented by the vendor");
            }
            break;
        }
    }

    void validateVideoSinkMetrics(int32_t id,
                                  vector<videoSinkMetrics_t> &videoSinkMetrics,
                                  videoSinkMetrics_t &actualMetrics,
                                  bool isTrickMode)
    {
        for (size_t i = 0; i < videoSinkMetrics.size(); ++i)
        {
            if(videoSinkMetrics[i].id != id)
                continue;

            //TODO: check how to validate this metric
            /*if(videoSinkMetrics[i].presentedFrames != -1 &&
               videoSinkMetrics[i].presentedFrames != actualMetrics.presentedFrames)
            {
                UT_ASSERT_TRUE(false);
            }*/
            UT_LOG_INFO("Video sink metrics (id=%d): received=%d presented=%d droppedLate=%d"
                        "droppedFRC=%d repeatedFRC=%d repeatedMiss=%d underflow=%d",
                        videoSinkMetrics[i].id,
                        videoSinkMetrics[i].receivedFrames,
                        videoSinkMetrics[i].presentedFrames,
                        videoSinkMetrics[i].framesDroppedLate,
                        videoSinkMetrics[i].framesDroppedFRC,
                        videoSinkMetrics[i].framesRepeatedFRC,
                        videoSinkMetrics[i].framesRepeatedMiss,
                        videoSinkMetrics[i].underflow);
            if(videoSinkMetrics[i].receivedFrames != -1)
            {
                if(isTrickMode)
                {
                    UT_ASSERT_TRUE(videoSinkMetrics[i].receivedFrames > 0);
                }
                else
                {
                    UT_ASSERT_EQUAL(videoSinkMetrics[i].receivedFrames,
                                    static_cast<int32_t>(gStreamConfiguration.numOfVideoFrames));
                }
            }
            else
            {
                UT_LOG_INFO("Video sink received frames metric is not yet implemented by the vendor");
            }

            if(videoSinkMetrics[i].framesDroppedLate != -1)
            {
                if(!isTrickMode)
                {
                    UT_ASSERT_EQUAL(videoSinkMetrics[i].framesDroppedLate, 0);
                }
            }
            else
            {
                UT_LOG_INFO("Video sink frames dropped late metric is not yet implemented by the vendor");
            }

            if(videoSinkMetrics[i].framesRepeatedMiss != -1)
            {
                UT_ASSERT_EQUAL(videoSinkMetrics[i].framesRepeatedMiss, 0);
            }
            else
            {
                UT_LOG_INFO("Video sink frames repeated miss metric is not yet implemented by the vendor");
            }
            if(videoSinkMetrics[i].underflow != -1)
            {
                if(!isTrickMode)
                {
                    UT_ASSERT_EQUAL(videoSinkMetrics[i].underflow, 0);
                }
            }
            else
            {
                UT_LOG_INFO("Video sink underflow metric is not yet implemented by the vendor");
            }
            break;
        }
    }

    void validateAVClockMetrics(int32_t id, vector<avClockMetrics_t> &avClockMetrics, bool isTrickMode)
    {
        for (size_t i = 0; i < avClockMetrics.size(); ++i)
        {
            if(avClockMetrics[i].id != id)
            continue;
            if(avClockMetrics[i].avSyncAccuracyMs != -1)
            {
                UT_LOG_INFO("AV sync accuracy (audio after video): %d ms", avClockMetrics[i].avSyncAccuracyMs);
                if(!isTrickMode && gStreamConfiguration.hasAvSyncLimits)
                {
                    UT_ASSERT_TRUE(avClockMetrics[i].avSyncAccuracyMs >= gStreamConfiguration.avSyncMinMs);
                    UT_ASSERT_TRUE(avClockMetrics[i].avSyncAccuracyMs <= gStreamConfiguration.avSyncMaxMs);
                }
            }
            else
            {
                UT_LOG_INFO("AV sync accuracy metric is not yet implemented by the vendor");
            }
            if(avClockMetrics[i].avResyncCount != -1)
            {
                UT_LOG_INFO("AV resync count: %d", avClockMetrics[i].avResyncCount);
                if(!isTrickMode)
                {
                    UT_ASSERT_EQUAL(avClockMetrics[i].avResyncCount, 0);
                }
            }
            else
            {
                UT_LOG_INFO("AV resync count metric is not yet implemented by the vendor");
            }
            break;
        }
    }

    void playWithTrickModes(std::string streamPath, std::vector<vtsL4TrickMode_t> trickModes)
    {
        string playerName = vts_av_parse_get_palayer("AVModule");

        mPlayer = VTSPlayer::create(playerName);
        if (!mPlayer)
        {
            UT_ASSERT_TRUE(false);
            UT_LOG_ERROR("Failed to create the player");
            return;
        }

        if (!mPlayer->init())
        {
            UT_ASSERT_TRUE(false);
            UT_LOG_ERROR("Player Init failed");
            return;
        }

        for(auto& trickMode: trickModes)
        {
            switch(trickMode.action)
            {
                case VTS_L4_PLAYER_PLAY:
                {
                    UT_LOG_INFO("Playing State: PLAY");
                    mPlayer->play(streamPath);
                    if (trickMode.duration > 0)
                    {
                        this_thread::sleep_for(chrono::seconds(trickMode.duration));
                    }
                    else
                    {
                        mPlayer->loop();
                    }
                    break;
                }
                case VTS_L4_PLAYER_PAUSE:
                {
                    UT_LOG_INFO("Playing State: PAUSE");
                    mPlayer->pause();
                    if (trickMode.duration > 0)
                    {
                        this_thread::sleep_for(chrono::seconds(trickMode.duration));
                    }
                    break;
                }
                case VTS_L4_PLAYER_STOP:
                {
                    UT_LOG_INFO("Playing State: STOP");
                    mPlayer->stop();
                    break;
                }
                case VTS_L4_PLAYER_SEEK:
                {
                    harvestVideoFirstFrame();
                    if(trickMode.position < 0)
                    {
                        UT_LOG_INFO("Playing JUMP Backward: %ld ms", trickMode.position);
                    }
                    else
                    {
                        UT_LOG_INFO("Playing JUMP Forward: %ld ms", trickMode.position);
                    }
                    mPlayer->seek(trickMode.position);
                    if (trickMode.duration > 0)
                    {
                        this_thread::sleep_for(chrono::seconds(trickMode.duration));
                    }
                    break;
                }
                case VTS_L4_PLAYER_TRICK_MODE:
                {
                    UT_LOG_INFO("Playing At Speed: %fx", trickMode.speed);
                    mPlayer->trickMode(trickMode.speed);
                    if (trickMode.duration > 0)
                    {
                        this_thread::sleep_for(chrono::seconds(trickMode.duration));
                    }
                    break;
                }
                default:
                    UT_LOG_ERROR("Unknown trick mode action: %d", trickMode.action);
                    UT_ASSERT_TRUE(false);
            }
        }
        harvestVideoFirstFrame();
        detectActiveComponents();
        UT_LOG_INFO("METRICS_DEBUG: Reading metrics before the player stops");
        getVideoDecoderMetrics(gVideoDecoderMetrics);
        if (auto* vm = findMetricsById(gVideoDecoderMetrics, activeVideoDecoderId()))
        {
            UT_LOG_INFO(
                "Video metrics BEFORE stop: ID=%d decodedFrames=%d "
                "errorFrames=%d droppedFrames=%d",
                vm->id,
                vm->decodedFrames,
                vm->errorFrames,
                vm->droppedFrames);
        }

        getAudioDecoderMetrics(gAudioDecoderMetrics);
        if (auto* am = findMetricsById(gAudioDecoderMetrics, activeAudioDecoderId()))
        {
            UT_LOG_INFO(
                "Audio metrics BEFORE stop: ID=%d decodedFrames=%d "
                "errorFrames=%d droppedFrames=%d",
                am->id,
                am->decodedFrames,
                am->errorFrames,
                am->droppedFrames);
        }

        getVideoSinkMetrics(gVideoSinkMetrics);
        getAVClockMetrics(gAVClockMetrics);

        bool isTrickMode = hasTrickModeAction(trickModes);
        validateAudioDecoderMetrics(activeAudioDecoderId(),
                                    gAudioDecoderMetrics, gActualAudioDecoderMetrics, isTrickMode);
        validateVideoDecoderMetrics(activeVideoDecoderId(),
                                    gVideoDecoderMetrics, gActualVideoDecoderMetrics, isTrickMode);
        validateVideoSinkMetrics(activeVideoSinkId(),
                                    gVideoSinkMetrics, gActualVideoSinkMetrics, isTrickMode);
        validateDecoderEvents();
        validateSinkEvents(buildExpectations(trickModes));
        validateAVClockEvents();
        validateAVClockMetrics(activeAVClockId(), gAVClockMetrics, isTrickMode);
        mPlayer->stop();
        mPlayer->close();
        mPlayer.reset();
    }

    void startTest(const char* moduleName, const char * testGroup, const char *testName)
    {
        UT_LOG_INFO("METRICS_DEBUG: Entering startTest()");
        UT_status_t status;
        bool requireQualityCheck = false;
        bool isAudioTrackSwitch = (strcmp(testName, "AudioTrackSwitch") == 0);
        bool isVideoTrackSwitch = (strcmp(testName, "VideoTrackSwitch") == 0);
        // TODO: Currently all platforms support only one id (0).
        // Update this at runtime when multi-instance support is available.
        int32_t id = 0;
        // Clear testStreams to avoid accumulating streams from previous runs
        gTestConfiguration.testStreams.clear();
        gTestConfiguration.trickModes.clear();

        status = vts_av_parse_testconfig(moduleName, testGroup, testName, gTestConfiguration);

        if(status != UT_STATUS_OK)
        {
            UT_LOG_INFO("Failed to parse the testconfiguration");
            UT_ASSERT_TRUE(false);
            return;
        }

        for(auto& stream: gTestConfiguration.testStreams)
        {
            UT_LOG_INFO("METRICS_DEBUG: Processing stream = %s", stream.c_str());
            status = vts_av_parse_streamconfig(stream, gStreamConfiguration);

            if(status != UT_STATUS_OK)
            {
                UT_LOG_INFO("Failed to parse the streamconfiguration");
                UT_ASSERT_TRUE(false);
                return;
            }

            UT_LOG_INFO(
                "Expected stream metrics: audioFrames=%u videoFrames=%u audioErrorFrames=%u videoErrorFrames=%u",
                gStreamConfiguration.numOfAudioFrames,
                gStreamConfiguration.numOfVideoFrames,
                gStreamConfiguration.numOfAudioErrorFrames,
                gStreamConfiguration.numOfVideoErrorFrames);
            UT_LOG_INFO("Testing Stream: %s", gStreamConfiguration.input.c_str());
            resetAllListeners();
            /* Get the metrics before start of play */
            AVBUFFER_GETMETRICS(gAVBufferManager, false, gBeforeHeapMetrics);
            AVBUFFER_GETMETRICS(gAVBufferManager, true, gBeforeSecureHeapMetrics);

	    if (isAudioTrackSwitch)
            {
               string playerName = vts_av_parse_get_palayer("AVModule");
               mPlayer = VTSPlayer::create(playerName);
               if (!mPlayer)
               {
                   UT_ASSERT_TRUE(false);
                   UT_LOG_ERROR("Failed to create the player");
                   return;
               }
               if (!mPlayer->init())
               {
                   UT_ASSERT_TRUE(false);
                   UT_LOG_ERROR("Player Init failed");
                   return;
               }
               // Start playback
               UT_LOG_INFO("[Test] Play stream");
               mPlayer->play(gStreamConfiguration.input);
               // Let track 1 play for 30 seconds
               this_thread::sleep_for(chrono::milliseconds(gTestConfiguration.playDealy));
               //this_thread::sleep_for(chrono::seconds(30));
               // Switch track 1 -> track 2
               UT_LOG_INFO("[Test] Switch audio track: 1 -> 2");
               bool switchResult = mPlayer->switchAudioTrack(1);
               UT_ASSERT_TRUE(switchResult);
               // Let track 2 play for 30 seconds
               this_thread::sleep_for(chrono::milliseconds(gTestConfiguration.playDealy));
               //this_thread::sleep_for(chrono::seconds(30));
               // Switch track 2 -> track 1
               UT_LOG_INFO("[Test] Switch audio track: 2 -> 1");
               switchResult = mPlayer->switchAudioTrack(0);
               UT_ASSERT_TRUE(switchResult);
               // Let track 1 play again for 15 seconds
               this_thread::sleep_for(chrono::milliseconds(gTestConfiguration.playDealy));
               //this_thread::sleep_for(chrono::seconds(30));
               validateTrackSwitchEvents();
               mPlayer->stop();
               mPlayer->close();
               mPlayer.reset();
            }

	    else if (isVideoTrackSwitch)
            {
               string playerName = vts_av_parse_get_palayer("AVModule");
               mPlayer = VTSPlayer::create(playerName);
               if (!mPlayer)
               {
                   UT_ASSERT_TRUE(false);
                   UT_LOG_ERROR("Failed to create the player");
                   return;
               }
               if (!mPlayer->init())
               {
                   UT_ASSERT_TRUE(false);
                   UT_LOG_ERROR("Player Init failed");
                   return;
               }
               // Start playback
               UT_LOG_INFO("[Test] Play stream");
               mPlayer->play(gStreamConfiguration.input);
               // Let track 1 play for 30 seconds
               this_thread::sleep_for(chrono::milliseconds(gTestConfiguration.playDealy));
               //this_thread::sleep_for(chrono::seconds(30));
               // Switch track 1 -> track 2
               UT_LOG_INFO("[Test] Switch video track: 1 -> 2");
               bool switchResult = mPlayer->switchVideoTrack(1);
               UT_ASSERT_TRUE(switchResult);
               // Let track 2 play for 30 seconds
               this_thread::sleep_for(chrono::milliseconds(gTestConfiguration.playDealy));
               //this_thread::sleep_for(chrono::seconds(30));
               // Switch track 2 -> track 1
               UT_LOG_INFO("[Test] Switch video track: 2 -> 1");
               switchResult = mPlayer->switchVideoTrack(0);
               UT_ASSERT_TRUE(switchResult);
               // Let track 1 play again for 15 seconds
               this_thread::sleep_for(chrono::milliseconds(gTestConfiguration.playDealy));
               //this_thread::sleep_for(chrono::seconds(30));
               validateTrackSwitchEvents();
               mPlayer->stop();
               mPlayer->close();
               mPlayer.reset();
            }

	    else
	    {
                UT_LOG_INFO("METRICS_DEBUG: Before playWithTrickModes");
                playWithTrickModes(gStreamConfiguration.input, gTestConfiguration.trickModes);
                UT_LOG_INFO("METRICS_DEBUG: After playWithTrickModes");
	    }
            this_thread::sleep_for(chrono::milliseconds(gTestConfiguration.playDealy));

            UT_LOG_INFO("METRICS_DEBUG: Playback section completed");

            /* Get the metrics after start of play */
            getAudioDecoderMetrics(gAudioDecoderMetrics);
            UT_LOG_INFO("METRICS_DEBUG: Video decoder list size = %d",
                            static_cast<int>(mVideoDecoderList.size()));
            getVideoDecoderMetrics(gVideoDecoderMetrics);
            UT_LOG_INFO("METRICS_DEBUG: Collected video metrics count = %d",
                            static_cast<int>(gVideoDecoderMetrics.size()));
            getVideoSinkMetrics(gVideoSinkMetrics);
            AVBUFFER_GETMETRICS(gAVBufferManager, false, gAfterHeapMetrics);
            AVBUFFER_GETMETRICS(gAVBufferManager, true, gAfterSecureHeapMetrics);

            /* check if the decoder freed all the buffer pools */
            UT_ASSERT_TRUE(gBeforeHeapMetrics.secure == gAfterHeapMetrics.secure);
            UT_ASSERT_TRUE(gBeforeHeapMetrics.bytesUsed == gAfterHeapMetrics.bytesUsed);
            UT_ASSERT_TRUE(gBeforeHeapMetrics.bytesTotal == gAfterHeapMetrics.bytesTotal);

            UT_ASSERT_TRUE(gBeforeSecureHeapMetrics.secure == gAfterSecureHeapMetrics.secure);
            UT_ASSERT_TRUE(gBeforeSecureHeapMetrics.bytesUsed == gAfterSecureHeapMetrics.bytesUsed);
            UT_ASSERT_TRUE(gBeforeSecureHeapMetrics.bytesTotal == gAfterSecureHeapMetrics.bytesTotal);

            requireQualityCheck = gTestConfiguration.userChoice;
            if(requireQualityCheck)
            {
		bool response;
		if (isAudioTrackSwitch)
		{
			response = validateTest(
					"\nWas the audio track switching smooth? (Y/N)?");
		}
		else if (isVideoTrackSwitch)
		{
                         response = validateTest(
                                        "\nWas the video track switching smooth? (Y/N)?");
		}
		else
		{
			response = validateTest(
                                        "\nIs the stream playback good (Y/N)?");
		}
                UT_ASSERT_TRUE(response);
            }
        }
    }

    static bool hasTrickModeAction(const std::vector<vtsL4TrickMode_t>& modes)
    {
        for(const auto& m : modes)
        {
            if(m.action == VTS_L4_PLAYER_SEEK ||
               m.action == VTS_L4_PLAYER_TRICK_MODE ||
               m.action == VTS_L4_PLAYER_PAUSE)
               {
                   return true;
               }
        }
        return false;
    }

    /* ===================== Event validation (issue: L4 listener checks) ===================== */

    struct EventExpectations
    {
        bool plainPlay = true;    // no pause/seek/trick => underflow not allowed
        bool expectEos = false;   // stream plays to completion
        int  seeks     = 0;       // each seek => flush + a new first frame
    };

    static EventExpectations buildExpectations(const std::vector<vtsL4TrickMode_t>& modes)
    {
        EventExpectations e;
        bool runToEnd = false;
        for (const auto& m : modes)
        {
            if (m.action == VTS_L4_PLAYER_SEEK) e.seeks++;
            if (m.action == VTS_L4_PLAYER_PLAY && (m.duration <= 0 || m.duration >= INT32_MAX)) runToEnd = true;
        }
        e.plainPlay = !hasTrickModeAction(modes);
        e.expectEos = runToEnd;
        return e;
    }

    /* If rdk-halif-aidl exposes an UNDEFINED_TIME constant, also compare against it here */
    static bool isValidPts(int64_t pts) { return pts >= 0; }

    /* One first-frame PTS per play/seek segment (the video listener only records the first one) */
    std::vector<int64_t> mVideoFirstPts;
    bool mActiveDetected = false;
    size_t mActAudioDec = 0, mActVideoDec = 0, mActAudioSink = 0, mActVideoSink = 0, mActAVClock = 0;

    int32_t activeAudioDecoderId()
    {
        return std::get<0>(mAudioDecoderList[mActAudioDec]).value;
    }

    int32_t activeVideoDecoderId()
    {
        return std::get<0>(mVideoDecoderList[mActVideoDec]).value;
    }

    int32_t activeVideoSinkId()
    {
        return std::get<0>(mVideoSinkList[mActVideoSink]).value;
    }

    int32_t activeAVClockId()
    {
        return std::get<0>(mAVClockList[mActAVClock]).value;
    }

    /* Unregister the old audio sink listener and register a fresh one (it has no reset) */
    void replaceAudioSinkListeners()
    {
        for (auto& [id, h, l] : mAudioSinkList)
        {
            AUDIOSINK_UNREGISTER_EVENT_SUCCESS(h, l);
            sp<AudioSinkEventListener> fresh = new AudioSinkEventListener(id.value);
            AUDIOSINK_REGISTER_EVENT_SUCCESS(h, fresh);
            l = fresh;
        }
    }

    /* Call at the start of every stream so events don't leak between streams */
    void resetAllListeners()
    {
        for (auto& [id, h, l] : mAudioDecoderList) { l->resetErrors(); l->resetStateChanges(); }
        for (auto& [id, h, l] : mVideoDecoderList) { l->resetQueues(); }
        for (auto& [id, h, l] : mVideoSinkList)
        {
            l->resetFirstFrameRendered();
            l->resetFlushComplete();
            l->resetEos();
            l->resetUnderflow();
            l->resetResumed();
            l->resetStateChanges();
        }
        for (auto& [id, h, l] : mAVClockList) { l->resetStateChanges(); }
        replaceAudioSinkListeners();
        mVideoFirstPts.clear();

        mActiveDetected = false;
        mActAudioDec = mActVideoDec = mActAudioSink = mActVideoSink = mActAVClock = 0;
    }

    /* Close the current play/seek segment: record its first-frame PTS, then re-arm the listener */
    void harvestVideoFirstFrame()
    {
        if (mVideoSinkList.empty()) return;
        detectActiveComponents();
        auto& vSink = std::get<2>(mVideoSinkList[mActVideoSink]);
        vSink->waitForFFR(chrono::milliseconds(2000));
        auto v = vSink->getFirstPTS();
        if(!v.empty())
        {
            mVideoFirstPts.push_back(v.front());
            UT_LOG_INFO("Event check : Video first-frame recorded: %lld (segments so far: %zu)",
                        static_cast<long long>(v.front()), mVideoFirstPts.size());
        }
        else
        {
            UT_LOG_ERROR("Event check : No video first frame within 2000ms");
        }
        vSink->resetFirstFrameRendered();
    }

    /* Pop until n items are read. Each empty attempt costs 1 s inside the listener. */
    template <typename F>
    static std::vector<int64_t> drainAtLeast(F&& getNext, size_t n, int attempts = 1)
    {
        std::vector<int64_t> out;
        while (out.size() < n && attempts > 0)
        {
            int64_t v = -1;
            if (getNext(v)) out.push_back(v); else --attempts;
        }
        return out;
    }

    /* Index of the first listener matching pred (polls up to timeoutMs), or -1 */
    template <typename List, typename Pred>
    static int findActive(List& list, Pred pred, int timeoutMs)
    {
        for (int t = 0; t <= timeoutMs; t += 50)
        {
            for (size_t i = 0; i < list.size(); ++i)
                if (pred(std::get<2>(list[i]))) return static_cast<int>(i);
            this_thread::sleep_for(chrono::milliseconds(50));
        }
        return -1;
    }

    template <typename T>
    static const T* findMetricsById(const std::vector<T>& v, int32_t id)
    {
        for (const auto& m : v) if (m.id == id) return &m;
        return nullptr;
    }

    /* The decoder/sink that reported STARTING -> STARTED is the one the player is using */
    void detectActiveComponents()
    {
        if (mActiveDetected) return;

        int ad = findActive(mAudioDecoderList, [](auto& l){
            return l->checkStateTransistion(AudioDecoderState::STARTING, AudioDecoderState::STARTED); }, 3000);
        int vd = findActive(mVideoDecoderList, [](auto& l){
            return l->checkStateTransistion(::com::rdk::hal::videodecoder::State::STARTING,
                                           ::com::rdk::hal::videodecoder::State::STARTED); }, 3000);
        int as = findActive(mAudioSinkList, [](auto& l){
            return l->checkStateTransistion(::com::rdk::hal::audiosink::State::STARTING,
                                           ::com::rdk::hal::audiosink::State::STARTED); }, 3000);
        int vs = findActive(mVideoSinkList, [](auto& l){
            return l->checkStateTransistion(videosink::State::STARTING, videosink::State::STARTED); }, 3000);

        int ac = findActive(mAVClockList, [](auto& l){
            return l->checkStateTransistion(::com::rdk::hal::avclock::State::READY,
                                           ::com::rdk::hal::avclock::State::STARTED); }, 3000);

        UT_ASSERT_TRUE(ad >= 0 && vd >= 0 && as >= 0 && vs >= 0 && ac >= 0);   // no component reported STARTING -> STARTED
        if (ad >= 0) mActAudioDec  = ad;    // on failure, fall back to index 0 so later checks still run
        if (vd >= 0) mActVideoDec  = vd;
        if (as >= 0) mActAudioSink = as;
        if (vs >= 0) mActVideoSink = vs;
        if (ac >= 0) mActAVClock = ac;

        UT_LOG_INFO("Event check : active audioDecoder=%d videoDecoder=%d audioSink=%d videoSink=%d avClock=%d",
                    activeAudioDecoderId(), activeVideoDecoderId(),
                    std::get<0>(mAudioSinkList[mActAudioSink]).value, activeVideoSinkId(), activeAVClockId());
        mActiveDetected = true;
    }


    void validateDecoderEvents()
    {
        UT_LOG_INFO("Starting to validate decoder Events");
        detectActiveComponents();
        UT_ASSERT_TRUE(!mAudioDecoderList.empty() && !mVideoDecoderList.empty());

        auto& aDec = std::get<2>(mAudioDecoderList[mActAudioDec]);
        auto& vDec = std::get<2>(mVideoDecoderList[mActVideoDec]);

        UT_ASSERT_EQUAL(aDec->getErrorCount(), static_cast<int32_t>(gStreamConfiguration.numOfAudioErrorFrames));
        UT_ASSERT_EQUAL(vDec->getErrorCount(), static_cast<int32_t>(gStreamConfiguration.numOfVideoErrorFrames));

        UT_ASSERT_TRUE(aDec->checkStateTransistion(AudioDecoderState::STARTING, AudioDecoderState::STARTED));
        UT_ASSERT_TRUE(vDec->checkStateTransistion(::com::rdk::hal::videodecoder::State::STARTING,
                                                  ::com::rdk::hal::videodecoder::State::STARTED));
    }

    void validateSinkEvents(const EventExpectations& e)
    {
        UT_LOG_INFO("Starting to validate Sink Events");
        detectActiveComponents();
        UT_ASSERT_TRUE(!mAudioSinkList.empty() && !mVideoSinkList.empty());
        auto& vSink = std::get<2>(mVideoSinkList[mActVideoSink]);
        auto& aSink = std::get<2>(mAudioSinkList[mActAudioSink]);
        const size_t expectedFirst = 1 + static_cast<size_t>(e.seeks);

        /* ---- Video sink ---- */
        UT_ASSERT_TRUE(mVideoFirstPts.size() == expectedFirst);   // one per segment
        for (auto pts : mVideoFirstPts) UT_ASSERT_TRUE(isValidPts(pts));

        if (e.expectEos)
        {
            UT_ASSERT_TRUE(vSink->waitForEosEvent(chrono::milliseconds(5000)));
            auto vEos = vSink->getEosPTS();
            UT_ASSERT_TRUE(!vEos.empty() && isValidPts(vEos.back()));
            UT_ASSERT_TRUE(!vEos.empty() && !mVideoFirstPts.empty() && isValidPts(vEos.back())
                           && vEos.back() >= mVideoFirstPts.back());
        }
        if (e.plainPlay) UT_ASSERT_EQUAL(vSink->getUnderflowCount(), 0);
        UT_ASSERT_TRUE(vSink->getResumedCount() >= vSink->getUnderflowCount());
        UT_ASSERT_TRUE(vSink->getFlushCompleteCount() >= e.seeks);
        UT_ASSERT_TRUE(vSink->checkStateTransistion(videosink::State::STARTING, videosink::State::STARTED));

        /* ---- Audio sink ---- */
        auto aFirst = drainAtLeast([&](int64_t& p){ return aSink->getNextFirstFrameRenderedPTS(p); }, expectedFirst);
        UT_ASSERT_TRUE(aFirst.size() >= expectedFirst);
        for (auto pts : aFirst) UT_ASSERT_TRUE(isValidPts(pts));

        if (e.expectEos)
        {
            auto aEos = drainAtLeast([&](int64_t& p){ return aSink->getNextEndOfStreamPTS(p); }, 1, 5);  // up to ~5 s
            UT_ASSERT_TRUE(!aEos.empty() && isValidPts(aEos.back()));
            UT_ASSERT_TRUE(!aEos.empty() && !aFirst.empty() && isValidPts(aEos.back())
                           && aEos.back() >= aFirst.back());
        }

        const int32_t aUnder = aSink->getUnderFlowCount(false);
        if (e.plainPlay) UT_ASSERT_EQUAL(aUnder, 0);
        if (aUnder > 0)
        {
            auto aResumed = drainAtLeast([&](int64_t& p){ return aSink->getNextAudioResumedPTS(p); }, aUnder);
            UT_ASSERT_TRUE(static_cast<int32_t>(aResumed.size()) >= aUnder);
        }
        UT_ASSERT_TRUE(aSink->getFlushCompleteCount(false) >= e.seeks);
        UT_ASSERT_TRUE(aSink->checkStateTransistion(::com::rdk::hal::audiosink::State::STARTING,
                                                   ::com::rdk::hal::audiosink::State::STARTED));
    }

    void validateAVClockEvents()
    {
        UT_LOG_INFO("Starting to validate AV clock Events");
        UT_ASSERT_TRUE(!mAVClockList.empty());
        if (mAVClockList.empty()) return;
        detectActiveComponents();

        auto& clk = std::get<2>(mAVClockList[mActAVClock]);
        UT_ASSERT_TRUE(clk->checkStateTransistion(::com::rdk::hal::avclock::State::READY,
                                                 ::com::rdk::hal::avclock::State::STARTED));
    }

    /* Track switches may or may not flush/underflow depending on the vendor, so those are not asserted */
    void validateTrackSwitchEvents()
    {
        harvestVideoFirstFrame();
        EventExpectations e;
        e.plainPlay = false;
        e.expectEos = false;
        e.seeks     = 0;
        validateDecoderEvents();
        validateSinkEvents(e);
        validateAVClockEvents();
    }

/*
    void startOTFCodecSwitchTest(const char* moduleName, const char * testGroup, const char *testName)
    {
        UT_status_t status;
        bool requireQualityCheck = false;
        gTestConfiguration.testStreams.clear();
        gTestConfiguration.trickModes.clear();

        status = vts_av_parse_testconfig(moduleName, testGroup, testName, gTestConfiguration);

        if(status != UT_STATUS_OK)
        {
            UT_LOG_INFO("Failed to parse the testconfiguration");
            UT_ASSERT_TRUE(false);
            return;
        }

        for(auto& stream: gTestConfiguration.testStreams)
        {
            status = vts_av_parse_streamconfig(stream, gStreamConfiguration);

            if(status != UT_STATUS_OK)
            {
                UT_LOG_INFO("Failed to parse the streamconfiguration");
                UT_ASSERT_TRUE(false);
                return;
            }
            UT_LOG_INFO("Testing Stream for OTF Codec Switching: %s", gStreamConfiguration.input.c_str());
            
            string playerName = vts_av_parse_get_palayer("AVModule");

            mPlayer = VTSPlayer::create(playerName);
            if (!mPlayer)
            {
                UT_ASSERT_TRUE(false);
                UT_LOG_ERROR("Failed to create the player");
                return;
            }

            if (!mPlayer->init())
            {
                UT_ASSERT_TRUE(false);
                UT_LOG_ERROR("Player Init failed");
                return;
            }

            // Start playing (starts with AAC by default)
            UT_LOG_INFO("[Test] Play stream");
            mPlayer->play(gStreamConfiguration.input);

            // Let the stream play for 5 seconds (AAC format)
            this_thread::sleep_for(chrono::seconds(5));

            // Switch to EAC3 on the fly
            UT_LOG_INFO("[Test] Switch audio codec on the fly: AAC -> EAC3");
            bool switchResult = mPlayer->switchAudioCodec(false); // false = EAC3
            UT_ASSERT_TRUE(switchResult);

            // Let the stream play for 5 seconds (EAC3 format)
            this_thread::sleep_for(chrono::seconds(5));

            // Switch back to AAC on the fly
            UT_LOG_INFO("[Test] Switch audio codec on the fly: EAC3 -> AAC");
            switchResult = mPlayer->switchAudioCodec(true); // true = AAC
            UT_ASSERT_TRUE(switchResult);

            // Let the stream play for 5 seconds (AAC format again)
            this_thread::sleep_for(chrono::seconds(5));

            // Stop playback
            mPlayer->stop();
            mPlayer->close();
            mPlayer.reset();

            this_thread::sleep_for(chrono::milliseconds(gTestConfiguration.playDealy));

            requireQualityCheck = gTestConfiguration.userChoice;
            if(requireQualityCheck)
            {
                bool response = validateTest("\nWas the OTF audio codec switching smooth (Y/N)?");
                UT_ASSERT_TRUE(response);
            }
        }
    } 
*/

    void readAndDiscardRestOfLine(FILE *in)
    {
        int c;
        while ((c = fgetc(in)) != EOF && c != '\n');
    }

    void readString(char *choice)
    {
        scanf("%s", choice);
        readAndDiscardRestOfLine(stdin);
    }

    bool validateTest(std::string query)
    {
        char response[3];
        std::string compare;
        std::cout << query << endl;
        readString(response);

        compare = response;

        if (compare == "y" || compare == "Y")
        {
            return true;
        }
        return false;
    }

    void TearDown() override
    {
    }
};

/**
 * @brief Test the ability to play media file
 *
 * This test verifies the playback of media file
 *
 * **Test Group ID:** 04@n
 * **Test Case ID:** 001@n
 *
 * **Test Procedure:**
 * Refer to UT specification documentation [audioDecoder_High-Level_TestSpecification.md](../../docs/pages/audioDecoder_High-Level_TestSpecification.md)
 */
UT_ADD_TEST(VTS_L4_AVMODULE, NormalPlay)
{
    const char *testName = "NormalPlay";

    startTest(mModuleName, mTestGroup, testName);
}

/**
 * @brief Test the ability to play media file with trick modes specified in configuration file
 *
 * This test verifies the playback of media file with trick modes specified in configuration file
 *
 * **Test Group ID:** 04@n
 * **Test Case ID:** 002@n
 *
 * **Test Procedure:**
 * Refer to UT specification documentation [audioDecoder_High-Level_TestSpecification.md](../../docs/pages/audioDecoder_High-Level_TestSpecification.md)
 */
UT_ADD_TEST(VTS_L4_AVMODULE, playBackWithTrickModes)
{
    const char *testName = "playBackWithTrickModes";

    startTest(mModuleName, mTestGroup, testName);
}


/**
 * @brief Test audio track switching
 *
 * This test verifies the ability to switch between audio tracks
 *
 * **Test Group ID:** 04@n
 * **Test Case ID:** 003@n
 *
 * **Test Procedure:**
 * Refer to UT specification documentation [audioDecoder_High-Level_TestSpecification.md](../../docs/pages/audioDecoder_High-Level_TestSpecification.md)
 */

UT_ADD_TEST(VTS_L4_AVMODULE, AudioTrackSwitch)
{
    const char *testName = "AudioTrackSwitch";

    startTest(mModuleName, mTestGroup, testName);
}

/**
 * @brief Test video track switching
 *
 * This test verifies the ability to switch between video channels
 *
 * **Test Group ID:** 04@n
 * **Test Case ID:** 003@n
 *
 * **Test Procedure:**
 * Refer to UT specification documentation [audioDecoder_High-Level_TestSpecification.md](../../docs/pages/audioDecoder_High-Level_TestSpecification.md)
 */

UT_ADD_TEST(VTS_L4_AVMODULE, VideoTrackSwitch)
{
    const char *testName = "VideoTrackSwitch";

    startTest(mModuleName, mTestGroup, testName);
}

/** @} */ // End of AV_MODULE_HALTEST_L4
/** @} */ // End of AV_MODULE_HALTEST
/** @} */ // End of AV_MODULE
/** @} */ // End of HPK
